// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// NBT-AAD: native wireless Android Auto daemon for the BMW NBT Evo ID6 head unit (Toyota GR Supra J29).
// Official source: https://github.com/Sq00ky/Supra-iDrive6-Android-Auto
//
// This file (and the whole of NBT-AAD) is licensed under the following terms:
//
// # PolyForm Noncommercial License 1.0.0
//
// <https://polyformproject.org/licenses/noncommercial/1.0.0>
//
// ## Acceptance
//
// In order to get any license under these terms, you must agree to them as both strict obligations and conditions to all your licenses.
//
// ## Copyright License
//
// The licensor grants you a copyright license for the software to do everything you might do with the software that would otherwise infringe the licensor's copyright in it for any permitted purpose.  However, you may only distribute the software according to [Distribution License](#distribution-license) and make changes or new works based on the software according to [Changes and New Works License](#changes-and-new-works-license).
//
// ## Distribution License
//
// The licensor grants you an additional copyright license to distribute copies of the software.  Your license to distribute covers distributing the software with changes and new works permitted by [Changes and New Works License](#changes-and-new-works-license).
//
// ## Notices
//
// You must ensure that anyone who gets a copy of any part of the software from you also gets a copy of these terms or the URL for them above, as well as copies of any plain-text lines beginning with `Required Notice:` that the licensor provided with the software.  For example:
//
// > Required Notice: Copyright Yoyodyne, Inc. (http://example.com)
//
// ## Changes and New Works License
//
// The licensor grants you an additional copyright license to make changes and new works based on the software for any permitted purpose.
//
// ## Patent License
//
// The licensor grants you a patent license for the software that covers patent claims the licensor can license, or becomes able to license, that you would infringe by using the software.
//
// ## Noncommercial Purposes
//
// Any noncommercial purpose is a permitted purpose.
//
// ## Personal Uses
//
// Personal use for research, experiment, and testing for the benefit of public knowledge, personal study, private entertainment, hobby projects, amateur pursuits, or religious observance, without any anticipated commercial application, is use for a permitted purpose.
//
// ## Noncommercial Organizations
//
// Use by any charitable organization, educational institution, public research organization, public safety or health organization, environmental protection organization, or government institution is use for a permitted purpose regardless of the source of funding or obligations resulting from the funding.
//
// ## Fair Use
//
// You may have "fair use" rights for the software under the law. These terms do not limit them.
//
// ## No Other Rights
//
// These terms do not allow you to sublicense or transfer any of your licenses to anyone else, or prevent the licensor from granting licenses to anyone else.  These terms do not imply any other licenses.
//
// ## Patent Defense
//
// If you make any written claim that the software infringes or contributes to infringement of any patent, your patent license for the software granted under these terms ends immediately. If your company makes such a claim, your patent license ends immediately for work on behalf of your company.
//
// ## Violations
//
// The first time you are notified in writing that you have violated any of these terms, or done anything with the software not covered by your licenses, your licenses can nonetheless continue if you come into full compliance with these terms, and take practical steps to correct past violations, within 32 days of receiving notice.  Otherwise, all your licenses end immediately.
//
// ## No Liability
//
// ***As far as the law allows, the software comes as is, without any warranty or condition, and the licensor will not be liable to you for any damages arising out of these terms or the use or nature of the software, under any kind of legal claim.***
//
// ## Definitions
//
// The **licensor** is the individual or entity offering these terms, and the **software** is the software the licensor makes available under these terms.
//
// **You** refers to the individual or entity agreeing to these terms.
//
// **Your company** is any legal entity, sole proprietorship, or other kind of organization that you work for, plus all organizations that have control over, are under the control of, or are under common control with that organization.  **Control** means ownership of substantially all the assets of an entity, or the power to direct its management and policies by vote, contract, or otherwise.  Control can be direct or indirect.
//
// **Your licenses** are all the licenses granted to you for the software under these terms.
//
// **Use** means anything you do with the software requiring one of your licenses.

#include "nbt_env.hpp"
#include "audio/config.hpp"
#include "car_config.hpp"
#include "screen_video.h"
#include "audio/a2i_audio.hpp"
#include "audio/backend.hpp"
#include "audio/browser_audio.hpp"
#include "volume.hpp"
#include "volume_osd.hpp"
#include "volume_pill.hpp"
#include "audio/bt_audio.hpp"
#include "audio/mic_uplink.hpp"
#include "video_manager.hpp"
#include "license_text.hpp"
#include "tcp_server.hpp"
#include "usb_accessory.hpp"
#include "usb_offer.hpp"
#include "usb_offer_osd.hpp"
#include "aa_control_msgs.hpp"
#include "session_owner.hpp"
#include "aa_session.hpp"
#include "bluetooth_manager.hpp"
#include "wireless_setup.hpp"
#include "alt_wifi.hpp"
#include "status_hint.hpp"
#include "wfd_own.hpp"     // DIRECT mode: nbt-aad's own passphrase on the car's Wi-Fi Direct group
#include "keyframe_ask.hpp"
#include "touch_probe.hpp"
#include "aa_keys.hpp"
#include "car/ccs_config.hpp"
#include "car/ccs_input.hpp"
#include "car/key_owner.hpp"
#include "car/favourite_preview.hpp"
#include "car/volume_input.hpp"
#include "car/input_activity.hpp"
#include "car/gps.hpp"
#include "car/vehicle.hpp"
#include "car/engine_temps_observer.hpp"
#include "radio/radio_tap.hpp"
#include "radio/radio_tile_config.hpp"
#include "most/client.hpp"
#include "most/trace.hpp"
#include "async_log.hpp"
#include "crash_handler.hpp"
#include "a2i_client.h"
#include "audio/media_state.hpp"
#include "audio/voice_scenario.hpp"
#include "audio/focus_volume_quiet.hpp"
#include "usb_log.hpp"
#include "spp_rereg.hpp"
#include "spp_link_policy.hpp"
#include "../tools/pf_aa.hpp"
#include "spp_direction.hpp"
#include "neutral_resume.hpp"
#include "tile_process.hpp"
#include "cluster/clock_line.hpp"   // car local time for the cluster day/time line
#include "cluster/nav_core.hpp"
#include "cluster/ric_media.hpp"
#include "cluster/ric_list_client.hpp"
#ifdef NBT_CLUSTER_VIDEO
#include "cluster/video/bridge.hpp"
#endif
#include "gesture_sniff.hpp"
#include "screenshot.hpp"
#include <termios.h>

#include <stdio.h>
#include <signal.h>
#include <unistd.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <pthread.h>
#include <time.h>
#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/ioctl.h>
#ifdef __QNX__
#include <sys/sockio.h>
#endif
#include <net/if.h>
#include "settings_report.hpp"   // [Settings] lines at start (host-tested)
#include <dirent.h>
#include <algorithm>

static volatile sig_atomic_t g_running = 1;
// Seconds since boot for the lifecycle log lines (the daemon log had no timestamps, so a bootloop/slow-quit log could
// not be timed against the iDrive app's log, which uses the same clock).
static double upSec() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}
static uint32_t upMs() { return (uint32_t)(upSec() * 1000.0); }
static nbt::AASession g_session;
static nbt::kombinav::KombiNav g_kombiNav;   // Android Auto turn arrows on the J29 cluster / HUD (opt-in)
static nbt::gesture::Sniffer g_gestureSniff;     // two-finger gesture -> next track in native audio (gesture_sniff.hpp)
static nbt::riclist::KombiMedia g_kombiMedia;
static nbt::ricown::KombiListClient g_kombiList;   // our own now-playing list instance on the cluster (J29 default; NBT_KOMBI_LIST)
static bool g_useProfileWheelPolicy = false;
static nbt::riclist::WheelTurns g_wheelTurns;      // thumb-wheel row from the rotation, when no cluster list is seen (#299)   // the track title in the cluster's track list (Native Functionality Media Controls Restore)
static nbt::most::Client g_most;             // the one MOST observe client, started once its consumers have attached
static nbt::car::CcsInput g_ccs;             // iDrive controller and voice button: a consumer of g_most
static nbt::car::VolumeInput g_carVolume;    // the car's master volume for the overlay: a consumer of g_most
static nbt::car::InputActivity g_carInput;   // any car control the driver touched: a consumer of g_most
static nbt::car::CarGps g_gps;               // the car's GPS fix: a consumer of g_most
static nbt::car::CarVehicle g_vehicle;       // the car's wheel speed, gear and parking brake: a consumer of g_most
// The temperatures page on the cluster (car/engine_temps_observer.hpp): reads oil, coolant and outside temperature while
// its box is ticked and hands them to the cluster map player (cluster/video/bridge.cpp) every 2 s.
static nbt::car::EngineTempsObserver g_engineTemps;
static void onEngineTemps(const nbt::car::EngineTemps& t, bool /*fahrenheit*/, bool /*on*/, void* /*user*/) {
#ifdef NBT_CLUSTER_VIDEO
    idriver_cluster_card_temps(t.oil, t.coolant, t.outside);
#else
    (void)t;
#endif
}
static nbt::RadioTap g_radioTap;             // the iDrive radio in the media tile: a consumer of g_most
static nbt::most::Trace g_mostTrace;         // NBT_MOST_LOG=1: logs what g_most sees
static nbt::car::FavouritePreview g_favouritePreview;
static volatile sig_atomic_t g_favouritePeek = 0;
static volatile sig_atomic_t g_favouriteTouchMask = 0;
static volatile sig_atomic_t g_favouriteInputSerial = 0;
static volatile sig_atomic_t g_mainWake = 0;   // cuts the main loop's 250 ms sleep short
// The Settings toggle (rhmiapp-87): the plugin writes /var/opt/aa/favourite-bar.disabled. Checked here, per
// frame, so the switch works without restarting the daemon (the env only forces the capturer off).
// The iDrive app's "Disable Favorites Bar" marker, in the data dir (favourite_colour.hpp, nbt_paths.hpp).
static bool favouriteBarOff() { return access(nbt::dataFile("favourite-bar.disabled").c_str(), F_OK) == 0; }
namespace nbt { int favouriteOverlayRun(int argc, char** argv); void favouriteOverlayStop(); }

// The favourite strip used to be a second process (nbt-aa-favourites, spawned through TileProcess). It is a thread of
// this daemon only: the helper binary and its fallback are gone, so an NBTApps package (nbt-aad + the plugin files)
// has everything.
static bool g_favInProc = false;
static pthread_t g_favOverlayThread;
static bool g_favOverlayRunning = false;
static void* favouriteOverlayThreadFn(void*) {
    char a0[] = "nbt-aa-favourites", a1[] = "follow", a2[] = "-", a3[16];
    snprintf(a3, sizeof(a3), "%d", (int)getpid());
    char* argv[] = { a0, a1, a2, a3, NULL };          // follow + owner pid: the thread ends with this process
    nbt::favouriteOverlayRun(4, argv);
    return NULL;
}

// NBT_FAVOURITE_PROBE=1: log every status frame from function block 0x15, whatever its function code.
// The point is to find out whether this car publishes the 8 favourite keys at all, and under which fkt.
static void onFavouriteProbe(const nbt::most::View& m, nbt::most::MsgClass, void*) {
    if (m.fblock != 0x15) return;
    char buf[64]; int n = 0;
    for (unsigned i = 0; i < m.len && i < 8; ++i) n += snprintf(buf + n, sizeof(buf) - n, "%02x", m.data[i]);
    if (n == 0) snprintf(buf, sizeof(buf), "-");
    printf("[FavProbe] inst=0x%02x fkt=0x%03x op=0x%x len=%u data=%s\n",
           (unsigned)m.inst, (unsigned)m.fkt, (unsigned)m.op, (unsigned)m.len, buf);
}
// The car's local clock (cluster/clock_line.hpp): the day-and-time line uses the car's zone, not UTC.
static void onCarClock(const nbt::most::View& m, void*) {
    long wall;
    if (!nbt::kombinav::parseCarClock(m.data, m.len, &wall)) return;
    const long off = nbt::kombinav::roundToQuarterHour(wall - long(time(NULL)));
    const long old = nbt::kombinav::carClockOffset();
    if (off == old) return;
    nbt::kombinav::carClockOffset() = off;
    printf("[CarClock] car local time is UTC%+ld:%02ld (MOST E0/01 fkt 515); the cluster clock follows it\n",
           off / 3600, (off < 0 ? -off : off) % 3600 / 60);
}

static void onFavouriteTouch(const nbt::most::View& m, void*) {
    if (favouriteBarOff()) return;
    if (g_favouritePreview.feed(m.fblock, m.inst, m.fkt, m.op, m.data, m.len, m.rxMs)) {
        unsigned mask=0;
        for(unsigned i=0;i<8;++i) if(m.data[i]) mask|=1u<<i;
        if(mask&&!g_favouriteTouchMask)g_favouriteInputSerial=(sig_atomic_t)(((unsigned)g_favouriteInputSerial+1u)&0x7fffffffu);
        g_favouriteTouchMask=(sig_atomic_t)mask;
        g_mainWake = 1;
        printf("[Favourites] touch rx=%u handled=%u mask=%u%u%u%u%u%u%u%u\n", m.rxMs, upMs(),
               (unsigned)m.data[0], (unsigned)m.data[1], (unsigned)m.data[2], (unsigned)m.data[3],
               (unsigned)m.data[4], (unsigned)m.data[5], (unsigned)m.data[6], (unsigned)m.data[7]);
    }
}

// ---- Single instance + control port (NBT_CTL=0 disables, NBT_CTL_PORT overrides 52790) -------------------
// The iDrive menu entry (plugin/libhmiaad.so) simply starts /opt/aa/nbt-aad every time it is selected. The first
// instance owns UDP 127.0.0.1:52790; a later instance finds the port taken, sends "show" to the running daemon
// and exits before touching the screen, firewall or Bluetooth. "show" puts the overlay back on top, "quit" stops.
static volatile sig_atomic_t g_showReq = 0;
static volatile sig_atomic_t g_showFromView = 0;    // ... because iDrive left the reverse / camera / park-assist view for it
static volatile sig_atomic_t g_hideReq = 0;   // iDrive app: a hard key took iDrive away from our held state (Fork F)
static int g_ctlFd = -1;

// ---- Screen ownership: who should see the display right now ---------------------------------------------
// The overlay is shown only while nothing else claims the screen:
//   g_userExit  - the driver left Android Auto (phone's "exit to car" icon, VideoFocusRequest UNFOCUSED); cleared by
//                 the iDrive Android Auto entry ("show"), by the phone asking for focus again, or by a new session.
//   g_gear      - car gear from the iDrive app (CDS "driving.gear", ctl message "gear <n>", also read from
//                 /dev/shmem/nbt-aad-gear at start). Reverse (NBT_GEAR_REVERSE, default 2) gives iDrive the screen
//                 for the camera; leaving reverse brings Android Auto back unless the driver had exited.
//   g_pdc       - park distance control / park assist state from the iDrive app (CDS "sensors.PDCStatus", ctl
//                 message "pdc <n>", /dev/shmem/nbt-aad-pdc at start). While it is active iDrive gets the screen for
//                 the parking view, from wherever the driver is - like native CarPlay when the park-assist button is
//                 pressed. NBT_PDC_ACTIVE lists the active values (default 1).
//   g_inputToPhone - touch / knob events reach the phone only while the overlay is up.
static volatile sig_atomic_t g_userExit = 0;
static volatile sig_atomic_t g_cpYielded = 0;   // CarPlay took the screen: Android Auto yielded completely (v1.9.48)
static volatile sig_atomic_t g_carExit = 0;   // minimized by the BACK hold: only the iDrive entry / a new session undoes it
// Phone focus and mic open/close used to be one slot. The main loop reads a value and then stores 0,
// so a newer request written in between was lost. A short queue keeps both.
enum { kSlotQ = 8 };
static int g_focusQ[kSlotQ];
static int g_focusN = 0;
static int g_micQ[kSlotQ];
static int g_micN = 0;
static pthread_mutex_t g_slotMu = PTHREAD_MUTEX_INITIALIZER;
static void pushSlot(int* q, int* n, int v) {
    pthread_mutex_lock(&g_slotMu);
    if (*n < kSlotQ) q[(*n)++] = v;
    else {
        memmove(q, q + 1, (kSlotQ - 1) * sizeof(int));
        q[kSlotQ - 1] = v;
    }
    pthread_mutex_unlock(&g_slotMu);
}
static bool popSlot(int* q, int* n, int* v) {
    pthread_mutex_lock(&g_slotMu);
    if (*n <= 0) { pthread_mutex_unlock(&g_slotMu); return false; }
    *v = q[0];
    memmove(q, q + 1, (size_t)(*n - 1) * sizeof(int));
    --*n;
    pthread_mutex_unlock(&g_slotMu);
    return true;
}
static volatile int g_gear = -1;
static volatile int g_pdc = -1;                    // -1 = unknown (no report yet)
// iDrive camera view (rhmiapp-46 "camera <ctx>"): the iDrive app saw a camera context (NBT_AA_CAMERA_CTX) in
// hmi.graphicalContext - the button-opened 360 / Top View, which neither reverse nor PDCStatus reports. 0 = none.
static volatile int g_camera = 0;

// ---- driving mode (Sport / Comfort / ECO PRO ...), like reverse -------------------------------------------------
// The iDrive app relays CDS driving.mode / driving.mode35up ('{"mode":%d}', libhmiremoting CCdsPropertyDrivingMode::
// onStatus, from the vehicle's FES VehicleDynamicSwitchHMI; 15 / 63 = not valid) as "drivemode <prop> <n>". With the
// iDrive menu checkbox "Show driving mode changes" (flag file below, read on every change) a change of mode makes
// Android Auto step aside for NBT_DRIVEMODE_SHOW_MS (default 3500) so iDrive's own driving-mode popup is visible, then
// it comes back by itself. The first value after start is only the baseline. Not car-verified.
static const char* const kDriveModeFlag   = "show-drivemode";   // nbt_paths.hpp flagSet()
static volatile int g_driveMode = -1;              // last valid mode (-1 = none yet)
static volatile uint32_t g_dmPeekUntil = 0;        // upMs() until which iDrive keeps the screen (0 = never set)
static volatile uint32_t g_dmPeekFrom = 0;         // upMs() from which it does (change + NBT_DRIVEMODE_DELAY_MS)
static volatile sig_atomic_t g_dmShown = 0;        // main loop: currently stepped aside for it
static bool showDriveModeOn() { return nbt::flagSet(kDriveModeFlag); }
static int driveModeShowMs() {
    const char* e = getenv("NBT_DRIVEMODE_SHOW_MS");
    int v = (e && *e) ? atoi(e) : 3500;
    return v < 500 ? 500 : (v > 15000 ? 15000 : v);
}
// v1.8.45 stepped aside ~0.3 s after the CDS value, before iDrive had drawn its driving-mode popup: the driver caught
// iDrive's blank Android Auto page in between (Supra, 2026-10-29). Wait this long first. 0 = at once.
static int driveModeDelayMs() {
    const char* e = getenv("NBT_DRIVEMODE_DELAY_MS");
    int v = (e && *e) ? atoi(e) : 400;
    return v < 0 ? 0 : (v > 3000 ? 3000 : v);
}
static bool driveModePeekDue() {   // a pending step-aside whose start time has come
    uint32_t until = g_dmPeekUntil, from = g_dmPeekFrom, now = upMs();
    return !g_dmShown && until != 0 && (int32_t)(now - from) >= 0 && (int32_t)(until - now) > 0;
}
static void onDriveModeMsg(const char* s) {
    // "<prop> <n> [<prev>]": rhmiapp-22 adds the value it had before (-1 = none, -2 = its first value came long after
    // subscribing). The app gets the current mode when it subscribes at iDrive start, but the daemon starts later and
    // only hears about changes, so the first press used to become the daemon's baseline (Supra nbt-aad-28: mode 3 at
    // 130.747, HMI popup took focus 30 ms later, AA stayed on top). With <prev> it is a change (car-verified,
    // nbt-aad-29: '4 -> 3' on the first press, iDrive visible ~0.4 s after the CDS value).
    int prop = -1, v = -1, prev = -1;
    int nf = sscanf(s, "%d %d %d", &prop, &v, &prev);
    if (nf < 2) { printf("[DriveMode] bad message '%s'\n", s); return; }
    if (nf < 3) prev = -1;
    const char* name = prop == 1 ? "driving.mode35up" : "driving.mode";
    bool valid = v >= 0 && !(prop == 1 ? v == 63 : v == 15);
    if (!valid) { printf("[DriveMode] %s = %d (not valid)\n", name, v); return; }
    int was = g_driveMode;
    g_driveMode = v;
    if (was < 0) {
        bool prevOk = prev >= 0 && !(prop == 1 ? prev == 63 : prev == 15) && prev != v;
        if (prevOk) was = prev;                                  // daemon restarted under a running iDrive app
        else if (prev != -2) { printf("[DriveMode] [%9.3f] %s = %d (initial mode)\n", upSec(), name, v); return; }
        else printf("[DriveMode] [%9.3f] %s = %d: first value, but long after the app subscribed (a change)\n",
                    upSec(), name, v);
    }
    if (was == v) return;
    if (!showDriveModeOn()) {
        printf("[DriveMode] %s %d -> %d (Show driving mode changes is off)\n", name, was, v);
        return;
    }
    const uint32_t now = upMs();
    const int delay = driveModeDelayMs();
    if (g_dmShown) {
        // Already stepped aside: another change only makes iDrive keep the screen longer.
        uint32_t until = now + (uint32_t)driveModeShowMs();
        g_dmPeekUntil = until ? until : 1;
    } else {
        uint32_t from = now + (uint32_t)delay;
        g_dmPeekFrom = from;
        uint32_t until = from + (uint32_t)driveModeShowMs();
        g_dmPeekUntil = until ? until : 1;
        if (!delay) g_mainWake = 1;
    }
    printf("[DriveMode] [%9.3f] %s %d -> %d: iDrive gets the screen%s%s for %d ms for its driving-mode display\n",
           upSec(), name, was, v, g_dmShown ? " (still)" : "", g_dmShown || !delay ? "" : " after NBT_DRIVEMODE_DELAY_MS",
           driveModeShowMs());
}
// DSC / DTC button ("same as sport mode"): the app sends "dsc <n> <prev>" when CDS driving.DSCActive changes, so
// iDrive's own DSC/DTC display gets the screen for the same fixed time as a driving-mode change and Android Auto
// comes back by itself.
static void onDscMsg(const char* s) {
    int v = -1, prev = -1;
    sscanf(s, "%d %d", &v, &prev);
    if (!showDriveModeOn()) { printf("[DSC] %d (Show driving mode changes is off)\n", v); return; }
    const uint32_t now = upMs();
    const uint32_t until = now + (uint32_t)driveModeShowMs();
    if (g_dmShown) {
        g_dmPeekUntil = until ? until : 1;
        printf("[DSC] [%9.3f] %d -> %d: iDrive keeps the screen longer for its DSC display\n", upSec(), prev, v);
        return;
    }
    g_dmPeekFrom = now;
    g_dmPeekUntil = until ? until : 1;
    g_mainWake = 1;
    printf("[DSC] [%9.3f] %d -> %d: iDrive gets the screen for %d ms for its DSC/DTC display\n",
           upSec(), prev, v, driveModeShowMs());
}

static const char* const kPdcFile = "/dev/shmem/nbt-aad-pdc";
// Starts at 0: the first main-loop tick writes the iDrive state file before it computes this, and a 1 here made
// every daemon start report "Android Auto on screen" for one tick (app log: hold fired, then 'stepped aside: event
// 50 -> iDrive main menu' a second later, before any phone was connected).
static volatile sig_atomic_t g_inputToPhone = 0;
static const char* const kGearFile = "/dev/shmem/nbt-aad-gear";
// Car day/night (iDrive app: CDS vehicle.dayNightChangeOver, message "daynight <n>", /dev/shmem/nbt-aad-daynight at
// start). Mapped the way factory CarPlay does (HmiMain3D CHmiCarPlayService::onDayNightChangeOver @0x4583a4):
// 2 = night, 1 = day, 0 = "no change", 3 = "not a valid signal". Sent to the phone as Android Auto night mode.
static volatile int g_dayNight = -1;
static const char* const kDayNightFile = "/dev/shmem/nbt-aad-daynight";
static int dayNightToNight(int v) { return v == 2 ? 1 : (v == 1 ? 0 : -1); }
static void readDayNightFile() {
    FILE* f = fopen(kDayNightFile, "r");
    if (!f) return;
    int v = -1;
    if (fscanf(f, "daynight %d", &v) == 1) {
        g_dayNight = v;
        printf("[Night] initial day/night change-over %d (from %s)\n", v, kDayNightFile);
    }
    fclose(f);
}

static const char* const kTunerFile = "/dev/shmem/nbt-aad-tuner";
static volatile int g_radioTileOn = 0;
static void readTunerFile() {
    FILE* f = fopen(kTunerFile, "r");
    if (!f) return;
    char b[512];
    const size_t n = fread(b, 1, sizeof(b) - 1, f);
    fclose(f);
    b[n] = 0;
    g_radioTap.applyCdsRecord(b, "file");
}

static void readPdcFile() {
    FILE* f = fopen(kPdcFile, "r");
    if (!f) return;
    int v = -1;
    if (fscanf(f, "pdc %d", &v) == 1) {
        g_pdc = v;
        printf("[Park] initial park-assist state %d (from %s)\n", v, kPdcFile);
    }
    fclose(f);
}

// sensors.PDCStatus values (libhmiremoting CCdsPropertyPDCStatus_Function::onStatus @0x2181ac, Ghidra): CAN status
// nibble 0xA_ -> 1, 0x7_ -> 0, 0xFF -> 3 (signal invalid), anything else -> 2. 1 is taken as "park assist on".
// NBT_PDC_ACTIVE (comma list, e.g. "1,2") overrides. Unknown (-1, no report yet) is never active.
static bool pdcActive(int v) {
    if (v < 0) return false;
    static int parsed = 0, n = 0, list[16];
    if (!parsed) {
        parsed = 1;
        const char* e = getenv("NBT_PDC_ACTIVE");
        for (const char* p = e; p && *p && n < 16;) {
            char* end = NULL;
            long x = strtol(p, &end, 0);
            if (end == p) break;
            list[n++] = (int)x;
            p = (*end == ',') ? end + 1 : end;
        }
    }
    if (n) { for (int k = 0; k < n; ++k) if (list[k] == v) return true; return false; }
    return v == 1;
}

static void readGearFile() {
    FILE* f = fopen(kGearFile, "r");
    if (!f) return;
    int g = -1;
    if (fscanf(f, "gear %d", &g) == 1) {
        g_gear = g;
        printf("[Gear] initial gear %d (from %s)\n", g, kGearFile);
        g_vehicle.gearFromApp(g);
    }
    fclose(f);
}

// Key ownership (car/key_owner.hpp; keyOwner() and publishKeyOwner() further down): what the control port feeds.
static uint32_t monoMs();
static void publishKeyOwner(bool stopping = false);
static volatile uint32_t g_hookBlockMs = 0;            // the hook's heartbeat in the app's last "keyhook N", every second
static volatile int g_hookKinds = 0;                   // its N: the controllers it handles (key_owner.hpp kKeeps...)
static volatile int g_viewReverse = -2;                // gear value of reverse, -2 = the gear is not used (main loop)
static volatile int g_viewPdc = 0;                     // park assist hides Android Auto (main loop)
static volatile sig_atomic_t g_cameraChosen = 0;       // Android Auto was picked over the camera / park-assist view that
static volatile sig_atomic_t g_parkChosen = 0;         // is still up (main loop)
static volatile sig_atomic_t g_reverseChosen = 0;
static volatile sig_atomic_t g_carPlayShown = 0;       // CarPlay took the screen from a connected phone (main loop)
// The hook really keeps Android Auto's keys from iDrive (hookKeeps() asks about this controller too).
// The hook passes everything once its heartbeat is this old (the app's poll is stuck, or iDrive restarted): the same value
// on the same clock with the same limit, so both sides change over together.
static bool hookBlocks() {
    const uint32_t t = g_hookBlockMs;
    return t && (int32_t)(monoMs() - t) < (int32_t)nbt::keyown::kFreshMs;
}

static uint16_t ctlPort() {
    const char* p = getenv("NBT_CTL_PORT");
    int v = (p && *p) ? atoi(p) : 52790;
    return (uint16_t)((v > 0 && v < 65536) ? v : 52790);
}

// Control port "media ..." (now-playing record or a transport key). False: nothing to reply.
static bool mediaCtlPrepare(const char* cmd, std::string& reply);
static void resetMedia(const char* why);   // now-playing record (defined with the media block below)

static void* ctlThread(void*) {
    char buf[512];
    while (g_running) {
        struct sockaddr_in from;
        socklen_t flen = sizeof(from);
        ssize_t n = recvfrom(g_ctlFd, buf, sizeof(buf) - 1, 0, (struct sockaddr*)&from, &flen);
        if (n <= 0) { if (n < 0 && errno != EINTR) usleep(200000); continue; }
        buf[n] = 0;
        if (!strncmp(buf, "ping", 4)) {
            const char* pong = "pong";
            sendto(g_ctlFd, pong, 4, 0, (struct sockaddr*)&from, flen);
            continue;
        }
        if (!strncmp(buf, "show view", 9)) {
            printf("[Ctl] 'show' from the iDrive app: iDrive left the reverse / camera / park-assist view for Android Auto.\n");
            g_showFromView = 1;
            g_showReq = 1;
            g_mainWake = 1;
        }
        else if (!strncmp(buf, "show", 4)) { printf("[Ctl] 'show' from a second launch (iDrive menu): overlay to front.\n"); g_showReq = 1; }
        else if (!strncmp(buf, "gear ", 5)) {
            int g = atoi(buf + 5);
            if (g != g_gear) printf("[Gear] gear %d -> %d (from iDrive app)\n", (int)g_gear, g);
            g_gear = g;
            g_vehicle.gearFromApp(g);
            publishKeyOwner();
        }
        else if (!strncmp(buf, "keyhook ", 8)) {         // the iDrive app's key hook keeps keys from iDrive
            int on = 0;
            unsigned beat = 0;                           // an older app does not send it: the time of arrival, then
            if (sscanf(buf + 8, "%d %u", &on, &beat) >= 1) {
                const bool was = hookBlocks();
                g_hookKinds = on;
                g_hookBlockMs = !on ? 0 : beat ? (uint32_t)beat : (monoMs() | 1u);
                if (was != (on != 0))
                    printf("[KeyHook] the iDrive app %s Android Auto's keys from iDrive\n", on ? "now keeps" : "no longer keeps");
                publishKeyOwner();
            }
        }
        else if (!strncmp(buf, "pdc ", 4)) {
            int v = atoi(buf + 4);
            if (v != g_pdc) printf("[Park] park-assist state %d -> %d (from iDrive app)\n", (int)g_pdc, v);
            g_pdc = v;
            publishKeyOwner();
        }
        else if (!strncmp(buf, "daynight ", 9)) {
            int v = atoi(buf + 9);
            if (v != g_dayNight) printf("[Night] day/night change-over %d -> %d (from iDrive app)\n", (int)g_dayNight, v);
            g_dayNight = v;
        }
        else if (!strncmp(buf, "tuner\n", 6)) {
            if (g_radioTileOn) g_radioTap.applyCdsRecord(buf, "app");
        }
        else if (!strncmp(buf, "media", 5) && (buf[5] == 0 || buf[5] == ' ' || buf[5] == '\n')) {
            std::string reply;
            if (mediaCtlPrepare(buf + 5, reply))
                sendto(g_ctlFd, reply.data(), reply.size(), 0, (struct sockaddr*)&from, flen);
        }
        else if (!strncmp(buf, "drivemode ", 10)) onDriveModeMsg(buf + 10);
        else if (!strncmp(buf, "dsc ", 4)) onDscMsg(buf + 4);
        else if (!strncmp(buf, "camera ", 7)) {
            int v = atoi(buf + 7);
            if (v != g_camera) printf("[Camera] iDrive camera view %d -> %d (from iDrive app)\n", (int)g_camera, v);
            g_camera = v;
            publishKeyOwner();
        }
        else if (!strncmp(buf, "quit", 4)) { printf("[Ctl] [%9.3f] 'quit' received.\n", upSec()); g_running = 0; }
        else if (!strncmp(buf, "hide", 4)) {
            // rhmiapp-101+ says why ("hide key", "hide popup <ctx>", "hide car <ctx>", "hide settings", "hide favourite"); older apps
            // send a bare "hide". The old log line blamed a hard key for every one of them (car 2026-11-28).
            const char* why = buf + 4;
            while (*why == ' ') ++why;
            if (!strncmp(why, "popup", 5))
                printf("[Ctl] 'hide' from the iDrive app: iDrive context %d came up on its own (warning / popup): Android Auto steps aside.\n", atoi(why + 5));
            else if (!strncmp(why, "car", 3))
                printf("[Ctl] 'hide' from the iDrive app: iDrive context %d took the focus with no driver input: Android Auto steps aside.\n", atoi(why + 3));
            else if (!strncmp(why, "key", 3))
                printf("[Ctl] 'hide' from the iDrive app: a hard key took iDrive elsewhere.\n");
            else if (!strncmp(why, "option", 6))
                printf("[Ctl] 'hide' from the iDrive app: OPTION opened our Settings page.\n");
            else if (!strncmp(why, "settings", 8))
                printf("[Ctl] 'hide' from the iDrive app: the driver opened iDrive Settings.\n");
            else if (!strncmp(why, "favourite", 9))
                printf("[Ctl] 'hide' from the iDrive app: a favourite key took iDrive to its screen.\n");
            else
                printf("[Ctl] 'hide' from the iDrive app (no reason given: older app).\n");
            g_hideReq = 1;
            g_mainWake = 1;
            publishKeyOwner();
        }
        else printf("[Ctl] unknown request '%s' ignored.\n", buf);
    }
    return NULL;
}

// Single instance, in two steps around the log start. ctlClaim() runs before startLog(), so a second start from the
// iDrive menu forwards its request and exits without ever opening the running daemon's RAM log (two processes
// appending to and rotating one log). It prints nothing: its result is said by ctlStart(), in the log.
// Returns false when another instance is running (request forwarded, caller exits).
static const char* g_ctlNote = NULL;   // why there is no control port (said by ctlStart)
static int g_ctlErr = 0;
static bool ctlClaim() {
    if (nbt::envFlag("NBT_CTL") == 0) { g_ctlNote = "NBT_CTL=0: single-instance control port off"; return true; }
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(ctlPort());
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { g_ctlErr = errno; g_ctlNote = "socket failed"; return true; }
    if (bind(fd, (struct sockaddr*)&a, sizeof(a)) == 0) { g_ctlFd = fd; return true; }
    int e = errno;
    if (e == EADDRINUSE) {
        const char* req = "show";
        sendto(fd, req, strlen(req), 0, (struct sockaddr*)&a, sizeof(a));
        close(fd);
        return false;
    }
    close(fd);
    g_ctlErr = e;
    g_ctlNote = "bind failed";
    return true;
}

// After the banner: serve the port ctlClaim() bound, or say why there is none.
static void ctlStart() {
    if (g_ctlFd < 0) {
        if (g_ctlErr) printf("[Ctl] %s (errno %d): continuing without control port.\n", g_ctlNote, g_ctlErr);
        else if (g_ctlNote) printf("[Ctl] %s.\n", g_ctlNote);
        return;
    }
    pthread_t t;
    if (pthread_create(&t, NULL, &ctlThread, NULL) == 0) pthread_detach(t);
    printf("[Ctl] control port 127.0.0.1:%u (single instance).\n", (unsigned)ctlPort());
}


// ---- Native wireless bring-up (default on; NBT_WIRELESS=0 disables) ---------------------------------
// Replaces "Start Head Unit Server" on the phone: the phone connects to us over
// Bluetooth RFCOMM (/dev/btspp<N>, served by Connectivity), we send the CarPlay AP
// credentials and our ip:port, and the phone then opens the TCP session itself.
static uint16_t g_aaPort = 5277;
static volatile int g_btLink = 0;              // wireless thread: phone's Bluetooth setup link (/dev/btspp0) is open
static volatile uint32_t g_btIdleSince = 0;     // wireless thread: waiting for that link since (monoSecs; 0 = not waiting)
static int g_noJoinRun = 0;                     // wireless thread: Wi-Fi handshakes in a row the phone never connected after
static const int kNoJoinHintTries = 3;          // ... before iDrive says "forget the phone, pair again" (a slow join is not a bad pairing)
// Seconds to wait for the phone's TCP connect after it closes Bluetooth having accepted the Wi-Fi details: joining
// the hotspot and DHCP can take longer than the old 8 s (car log #341: the phone was still in the ARP table as
// "incomplete" when we gave up). NBT_WIFI_JOIN_WAIT_S=5..90, default 20.
static int wifiJoinWaitS() {
    const char* e = getenv("NBT_WIFI_JOIN_WAIT_S");
    int v = (e && *e) ? atoi(e) : 20;
    return v < 5 ? 5 : v > 90 ? 90 : v;
}
static volatile uint32_t g_noJoinAt = 0;        // wireless thread: phone took the Wi-Fi details, never joined (monoSecs)
static int g_wfdMissing = nbt::WFD_MISSING_NOTHING;   // DIRECT: what the last link could not offer (logNoApConfig)
static volatile int g_apCfgState = -1;   // wireless thread's apCfgState: -1 not checked, 0 no usable Wi-Fi, 1 present

// Menu-entry status for the iDrive plugin (libNbtAad.so polls it once a second): "<state> <pid> <overlay>" in
// /dev/shmem/nbt-aad-state, state = idle | connecting | connected, overlay = 1 while Android Auto is on screen and
// the knob drives the phone (the plugin then ignores Force Stop / Restart: those presses can only be stray knob
// input reaching the iDrive menu under the overlay), 3 = same, MENU / COM / MEDIA / NAV / MAP went to the phone in the last 3 s
// (the plugin re-holds iDrive instead of treating MENU as a hard key), 4 = same, another car control in the last 3 s,
// 5 = same, only the knob turned or was pushed in the last 3 s (v1.9.19), 2 = same, and BACK is being held (hold timer running): iDrive
// sees the BACK press too and leaves the blank state, and the plugin must not put it back while the hold may still
// minimize Android Auto (car 2026-10-28, rhmiapp-11: refocus fought the minimize).
static const char* const kUiStateFile = "/dev/shmem/nbt-aad-state";
static void writeStatus(const char* state);    // defined after the session globals it reads
static unsigned s_statusTick = 0;               // main-loop ticks since the status/hint files were written
static std::string g_carplayIni;               // carplay.ini path car_config resolved, "" = none
// Car manufacturer (rhmiapp-96): the Settings page writes /var/opt/aa/vehicle (auto|bmw|toyota|mini|rollsroyce).
// "auto" means: say nothing and let car_config.hpp read the car's carplay.ini, which is what it already does when
// NBT_VEHICLE is unset. An explicit NBT_VEHICLE in nbt-aad.env still wins over the file.
// In the data dir (nbt_paths.hpp): /var/opt/aa on a hand install, the package's data dir with NBTApps.
static const char* const kStatusFile = "/dev/shmem/nbt-aad-status";
static void applyVehicleChoice() {
    if (getenv("NBT_VEHICLE")) { printf("[Car] NBT_VEHICLE from the environment: %s\n", getenv("NBT_VEHICLE")); return; }
    const nbt::FilePath choicePath = nbt::dataFile("vehicle");
    const char* kVehicleChoiceFile = choicePath.c_str();
    FILE* f = fopen(kVehicleChoiceFile, "r");
    if (!f) return;
    char v[24] = {0};
    if (fscanf(f, "%23s", v) != 1) v[0] = 0;
    fclose(f);
    if (!v[0] || !strcmp(v, "auto")) { printf("[Car] vehicle: auto (carplay.ini decides)\n"); return; }
    if (strcmp(v,"bmw") && strcmp(v,"toyota") && strcmp(v,"mini") && strcmp(v,"rollsroyce")) {
        printf("[Car] %s says '%s', which is not a vehicle; ignoring\n", kVehicleChoiceFile, v);
        return;
    }
    setenv("NBT_VEHICLE", v, 1);
    printf("[Car] vehicle from %s: %s\n", kVehicleChoiceFile, v);
}

// A short machine token for the iDrive Settings page: the plugin turns it into a sentence. Written with the same
// record as the UI state, so the two never disagree about whether nbt-aad is running.
// <data dir>/bootguard (nbt_paths.hpp).
static const char* const kBootGuardName = "bootguard";
// Sixth record field: BrowserAudio::lastBuildMs() (0 = none / not browser mode), so the iDrive app can tell the
// Media/Radio screen iDrive opens for our own audio source build from an iDrive popup (v1.9.124).
static volatile uint32_t g_srcBuildMs = 0;
// Seventh record field: the iDrive app's key hook (rhmiapp/key_hook.hpp), which keeps Android Auto's hard keys from
// reaching iDrive. NBT_KEY_BLOCK in nbt-aad.env: 0 / unset = off, 1 = install it and only log what it would do, 2 = block.
// NBT_KEY_HOOK_BENCH=1 (IDEmu): also with no phone, as if one were connected and on screen.
// NBT_KEY_BLOCK_ALLOW_UNTESTED_FIRMWARE_VERSIONS=1: also on an iDrive the hook was never tested on (key_hook.hpp). Whose key
// is whose: keyOwner() below.
static bool menuOpensIdrive();
static uint32_t monoMs();
static int keyHookField() {
    static int s_mode = -1, s_value = 0;
    if (s_mode < 0) {
        const char* e = getenv("NBT_KEY_BLOCK");
        s_mode = (e && *e) ? atoi(e) : 0;
        if (s_mode < 0 || s_mode > 2) s_mode = 0;
        const int bench = nbt::envFlag("NBT_KEY_HOOK_BENCH") == 1 ? 8 : 0;
        const int untested = nbt::envFlag("NBT_KEY_BLOCK_ALLOW_UNTESTED_FIRMWARE_VERSIONS") == 1 ? 32 : 0;
        if (s_mode) {
            s_value = s_mode | bench | untested;
            printf("[KeyHook] asking the iDrive app for its key hook (%s%s%s)\n",
                   s_mode == 2 ? "keep Android Auto's keys from iDrive" : "log only",
                   untested ? ", also on an untested firmware" : "", bench ? ", bench: also with no phone" : "");
        }
    }
    return s_value;
}
// ---- whose key is it (car/key_owner.hpp) ----------------------------------------------------------------------------
// One answer for both sides: the hook in iDrive reads the published record at a key press, onKnobEvent() asks keptKeys()
// for its own copy of the same press. The record is rewritten on every main-loop pass and at once when an input changes.
// Both go by the published record (keptKeys()), its age included: once it is too old the hook passes everything.
static bool sessionActiveNow();
static bool pdcActive(int v);
static nbt::keyown::Owner keyOwner() {
    static const bool bench = nbt::envFlag("NBT_KEY_HOOK_BENCH") == 1;
    nbt::keyown::In in;
    in.connected = bench || sessionActiveNow();
    in.shown = bench || (g_inputToPhone && !g_hideReq);
    // A view Android Auto was picked over no longer counts, but only while Android Auto is really there.
    in.carView = (g_gear == g_viewReverse && !(g_reverseChosen && in.shown)) ||
                 (g_viewPdc && pdcActive(g_pdc) && !(g_parkChosen && in.shown)) ||
                 (g_camera > 0 && !(g_cameraChosen && in.shown));
    in.carPlay = g_carPlayShown != 0;
    in.knob = g_ccs.attached();
    in.menuIdrive = menuOpensIdrive();
    in.phoneMask = g_ccs.phoneKeyMask();
    return nbt::keyown::decide(in);
}
// The app says which controllers its hook handles (an app from before CCS35up support: the older one only). With any other
// one iDrive still gets everything, so the rules for that apply.
static bool hookKeeps() {
    if (!hookBlocks()) return false;
    const int proto = g_ccs.hookProtocol();
    if (g_hookKinds & proto) return true;
    static bool s_told = false;
    if (!s_told) printf("[KeyHook] the hook does not handle this controller (kind %d, the app handles %d): iDrive gets its keys "
                        "too\n", proto, (int)g_hookKinds);
    s_told = true;
    return false;
}
static volatile uint32_t g_ownPubMask = 0, g_ownPubMs = 0;   // the record as last written (publishKeyOwner)
static volatile bool g_ownPubbed = false;
// False: the hook passes every key to iDrive now. Otherwise *mask is what it keeps from iDrive.
static bool keptKeys(uint32_t* mask) {
    if (!hookKeeps() || !g_ownPubbed || (int32_t)(monoMs() - g_ownPubMs) > (int32_t)nbt::keyown::kFreshMs) return false;
    *mask = g_ownPubMask;
    return true;
}
// Which of key_owner.hpp's inputs an event is about, -1 for the steering wheel and the voice button.
static int ownerGroup(const char* what) {
    if (!what) return -1;
    if (!strcmp(what, "ROTARY")) return nbt::keyown::kTurn;
    if (!strcmp(what, "PUSH")) return nbt::keyown::kPush;
    if (!strncmp(what, "TILT_", 5)) return nbt::keyown::kTilt;
    return nbt::car::CcsDecoder::slotByName(what);
}
static void publishKeyOwner(bool stopping) {
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    static int fd = -1;
    static uint32_t last = 0xFFFFFFFFu;
    pthread_mutex_lock(&mu);
    if (fd < 0) fd = open(nbt::keyown::kPath, O_WRONLY | O_CREAT, 0666);   // never truncated: the hook holds it open
    if (fd >= 0) {
        static bool s_stopped = false;                   // for good: the control thread still publishes during the shutdown
        if (stopping || !g_running) s_stopped = true;
        nbt::keyown::Owner o = { 0, 0 };
        if (!s_stopped) o = keyOwner();
        const nbt::keyown::Rec r = nbt::keyown::pack(o, monoMs());
        const bool ok = pwrite(fd, &r, sizeof(r), 0) == (ssize_t)sizeof(r);
        if (ok) { g_ownPubMask = o.mask; g_ownPubMs = r.ms; g_ownPubbed = true; }
        if ((o.mask | o.flags << 16) != last && hookBlocks()) {
            last = o.mask | o.flags << 16;
            printf("[KeyHook] [%9.3f] Android Auto's keys:", upSec());
            for (int s = 0; s < nbt::keyown::kGroups; ++s)
                if (o.mask & (1u << s)) printf(" %s", nbt::keyown::groupName(s));
            printf("%s%s\n", o.mask ? "" : " none", ok ? "" : " (record NOT written)");
        }
    }
    pthread_mutex_unlock(&mu);
}
// The record alone (writeUiState adds the status/hint files). Returns whether the record went in.
static bool writeUiRecord(const char* state, int overlay, bool favouritePeek) {
    // One fixed record, written over the previous bytes before the file is shortened. QNX /dev/shmem
    // has no rename(), and opening with O_TRUNC left a moment where the plugin read nothing and then
    // tried to bind the control port itself.
    // The fourth field marks a temporary favourite preview. Older readers ignore it. A paired plugin must
    // understand it before enabling this feature, or it may treat a preview as an ordinary exit.
    // The overlay is 0 hidden, 1 on screen, 2 BACK held, 3 menu key, 4 car
    // control, 5 knob turn / push only).
    // fscanf("%23s %d %d") still matches.
    char rec[80];
    int n = snprintf(rec, sizeof(rec), "%-11.11s %10d %d %d %u %u %d\n", state ? state : "idle", (int)getpid(),
                     overlay, favouritePeek ? 1 : 0, (unsigned)g_favouriteTouchMask, (unsigned)g_srcBuildMs,
                     keyHookField());
    if (n < 0) return false;
    int fd = open(kUiStateFile, O_WRONLY | O_CREAT, 0666);
    static bool s_warned = false;
    if (fd < 0) {
        if (!s_warned) { printf("[UiState] cannot write %s: %s\n", kUiStateFile, strerror(errno)); s_warned = true; }
        return false;
    }
    fchmod(fd, 0666);   // readable by HmiMain3D whatever our umask is
    if (lseek(fd, 0, SEEK_SET) == (off_t)-1 && !s_warned) {
        printf("[UiState] seek failed on %s\n", kUiStateFile);
        s_warned = true;
    }
    ssize_t w = write(fd, rec, (size_t)n);
    if (w == n) ftruncate(fd, n);   // drop a longer old record only after the new line is in place
    else if (!s_warned) { printf("[UiState] short write to %s\n", kUiStateFile); s_warned = true; }
    close(fd);
    return w == n;
}
static void writeUiState(const char* state, int overlay, bool favouritePeek) {
    writeUiRecord(state, overlay, favouritePeek);
    writeStatus(state);
}
static volatile bool g_sessionActive = false;   // AA session running (set by connect/end callbacks)
static nbt::SessionOwner g_owner;               // which transport that session came in on (session_owner.hpp)
// NBT_USB_OFFER=1: Wi-Fi by default, a "switch to USB?" popup for a phone plugged in during a Wi-Fi session.
static nbt::UsbOffer g_usbOffer;
// Accepted, and the Wi-Fi session was asked to end with a ByeByeRequest (serviceUsbOffer): only from then on may the USB
// watcher switch the phone while a Wi-Fi session is still there (the phone did not answer the goodbye in time).
static volatile bool g_offerByeDone = false;
static pthread_mutex_t g_connectMutex = PTHREAD_MUTEX_INITIALIZER;   // serializes startSession() (TCP and USB)
static bool sessionActiveNow() { return g_session.isActive(); }
static bool wirelessSessionActive() { return g_owner.get() == nbt::kTransportTcp; }
static nbt::VideoManager* g_video = NULL;       // for the session callbacks (valid between init and teardown)
// The audio mode (NBT_AUDIO_MODE=bt|browser|a2i, audio/backend.hpp): BtAudio, BrowserAudio or A2iAudio, picked once
// at start-up. Same lifetime rule as g_video.
static nbt::AudioBackend* g_audioBackend = NULL;

// Status facts, in the order that decides how a phone can reach nbt-aad:
//   1. carplay.ini exists (car_config.hpp resolved it, NBT_CARPLAY_INI included) -> the phone joins that network
//   2. else wfd0 holds an address (measured with ifconfig)                        -> Wi-Fi Direct
//   3. else                                                                        -> USB is the only way
// The plugin renders "state|carplay|wfd|usb|transport" as a sentence naming the missing thing.
static struct { int wfd, usb, at; } s_statusFacts = { -1, -1, 0 };
static void probeStatusFacts(uint32_t now) {
    if (s_statusFacts.at && (uint32_t)(now - s_statusFacts.at) < 15000u) return;
    s_statusFacts.at = (int)now;
    std::string why;
    const char* ifn = getenv("NBT_WFD_IF");
    s_statusFacts.wfd = nbt::wfdInterfaceHasAddress(ifn && *ifn ? ifn : "wfd0", &why) ? 1 : 0;
    static int loggedWfd = -1;
    if (loggedWfd != s_statusFacts.wfd) {
        loggedWfd = s_statusFacts.wfd;
        printf("[Status] wifi-direct usable=%d (%s)\n", s_statusFacts.wfd, why.c_str());
    }
    s_statusFacts.usb = access("/dev/io-usb", F_OK) == 0 ? 1 : 0;
}
static uint32_t monoSecs();
static const char* const kHintFile = "/dev/shmem/nbt-aad-hint";
static void writeStatus(const char* state) {
    const char* tok = "waiting-phone";
    if (!strcmp(state, "connected")) tok = "connected";
    else if (!strcmp(state, "connecting")) tok = "connecting";
    probeStatusFacts((uint32_t)upMs());
    const char* transport = g_owner.get() == nbt::kTransportTcp ? "wifi" : (g_sessionActive ? "usb" : "-");
    char rec[72];
    snprintf(rec, sizeof(rec), "%s|%d|%d|%d|%s", tok, g_carplayIni.empty() ? 0 : 1, s_statusFacts.wfd,
             s_statusFacts.usb, transport);
    int fd = open(kStatusFile, O_WRONLY | O_CREAT, 0666);
    if (fd < 0) return;
    fchmod(fd, 0666);
    if (write(fd, rec, strlen(rec)) == (ssize_t)strlen(rec)) ftruncate(fd, (off_t)strlen(rec));
    close(fd);

    // "net|hint" (status_hint.hpp): the network offered to the phone, and why a waiting phone is stuck.
    const char* net = !nbt::altWifiPrefersCarplay() ? "wfd" : (g_carplayIni.empty() ? "-" : "cp");
    const char* hint = "-";
    if (!strcmp(tok, "waiting-phone")) {
        // DIRECT with wfd0 up but no group name: the passphrase is fine, only NBT_WFD_SSID is missing. Otherwise no
        // config at all (or DIRECT on a wfd0 without an address): nothing wireless can be offered, use USB.
        const bool direct = nbt::altWifiMode() == nbt::ALT_WIFI_DIRECT;
        int wifi = nbt::kHintWifiOk;
        if (direct && s_statusFacts.wfd == 1 && g_wfdMissing == nbt::WFD_MISSING_SSID) wifi = nbt::kHintWifiNoSsid;
        else if (g_apCfgState == 0 || (direct && s_statusFacts.wfd == 0)) wifi = nbt::kHintWifiNone;
        hint = nbt::statusHint(nbt::btRefusedRun(), monoSecs(), g_noJoinAt, g_btIdleSince, nbt::btPhoneConnState(), wifi,
                               nbt::btA2dpState());
    } else if (!strcmp(tok, "connecting"))
        hint = nbt::connectingHint(monoSecs(), g_noJoinAt);
    static const char* s_lastHint = "-";
    if (strcmp(hint, s_lastHint)) {
        printf("[Status] iDrive hint: %s (%s)\n", hint,
               !strcmp(hint, "coding") ? "the car keeps refusing the phone's Android Auto link: coding-requirements.md"
               : !strcmp(hint, "btaudio") ? "the car keeps refusing the phone's Android Auto link while the phone has no Bluetooth audio link to it: turn on Bluetooth audio for the phone in iDrive (Audio), or delete and re-pair with Audio ticked"
               : !strcmp(hint, "nojoin") ? "the phone took the Wi-Fi details but never joined: forget the phone in the car, pair again"
               : !strcmp(hint, "bt") ? "phone on Bluetooth but no Android Auto link: forget the phone in the car, pair again"
               : !strcmp(hint, "nowifi") ? "no usable Wi-Fi network in the car (no CarPlay hotspot, no Wi-Fi Direct): use USB"
               : !strcmp(hint, "nossid") ? "Wi-Fi Direct is up but its group name was not found: set NBT_WFD_SSID"
               : !strcmp(hint, "nophone") ? "no phone connected over Bluetooth: waiting for a Bluetooth device"
               : "none");
        s_lastHint = hint;
    }
    snprintf(rec, sizeof(rec), "%s|%s", net, hint);
    fd = open(kHintFile, O_WRONLY | O_CREAT, 0666);
    if (fd < 0) return;
    fchmod(fd, 0666);
    if (write(fd, rec, strlen(rec)) == (ssize_t)strlen(rec)) ftruncate(fd, (off_t)strlen(rec));
    close(fd);
}


// Prints the Wi-Fi clients the head unit currently knows on the AP subnet (ARP table), so a log
// shows whether the phone actually joined the network it was offered: the /24 of the address the daemon listens on
// (CarPlay hotspot 172.16.224.x, Wi-Fi Direct 172.16.222.x, or NBT_AP_IP's). It used to look for 172.16.224. only and
// so reported "none" for every Wi-Fi Direct run.
static void logStations(const char* tag) {
    std::string net = nbt::subnetPrefix24(nbt::wirelessListenIp());
    if (net.empty()) net = "172.16.224.";
    FILE* p = popen("arp -an", "r");
    if (!p) return;
    char line[256];
    int n = 0;
    while (fgets(line, sizeof(line), p)) {
        if (strstr(line, net.c_str())) {
            size_t l = strlen(line);
            while (l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
            printf("[Wireless] AP client (%s): %s\n", tag, line);
            ++n;
        }
    }
    pclose(p);
    if (!n) printf("[Wireless] AP clients (%s): none in ARP table (%sx)\n", tag, net.c_str());
}

// The head unit numbers its SPP links /dev/btspp0, 1, ... in connect order, so another Bluetooth
// serial user (BMW Connected / MyBMW) can own btspp0 while Android Auto lands on btspp1. Scan the
// nodes and skip the ones recognised as not ours until they disappear. NBT_BTSPP_DEV pins one node.
static const int kSppNodes = 8;
static bool g_sppForeign[kSppNodes];
static nbt::SppSilencePolicy g_sppSilence;   // silent (non-Android-Auto) links: MyBMW / BMW Connected / AAIdrive
static uint32_t monoSecs();

// BMW/MINI default: 2 silent links in a row put a node on hold for 60 s, so the car's own BMW Apps handler
// (NBTMediaMainApp A4AHandler on /dev/btspp0) keeps the MyBMW link that AAIdrive rides on. Toyota: off (no BMW
// Apps). NBT_SPP_SILENT_STRIKES=0 turns it off, NBT_SPP_SILENT_HOLD_S sets the hold.
static void configureSppSilence() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    const nbt::CarConfig& cc = nbt::carConfig();
    const char* e = getenv("NBT_SPP_SILENT_STRIKES");
    int limit = (e && *e) ? atoi(e) : (cc.bmw ? 2 : 0);
    const char* h = getenv("NBT_SPP_SILENT_HOLD_S");
    int hold = (h && *h) ? atoi(h) : 60;
    g_sppSilence.configure(limit, hold > 0 ? (uint32_t)hold : 60u);
    const char* pk = getenv("NBT_SPP_PEEK_MS");
    int peek = (pk && *pk) ? atoi(pk) : (cc.bmw ? 300 : 0);
    nbt::setSppPeekMs(peek);
    if (peek > 0)
        printf("[Wireless] listening %d ms on each new Bluetooth serial link before writing (a MyBMW link that speaks "
               "first is left alone; NBT_SPP_PEEK_MS=0 turns this off)\n", peek);
    if (limit > 0)
        printf("[Wireless] a Bluetooth serial link that never answers like Android Auto %d times in a row is left to the "
               "car's BMW Apps (MyBMW / BMW Connected / AAIdrive) for %u s (NBT_SPP_SILENT_STRIKES=0 turns this off)\n",
               limit, g_sppSilence.holdSeconds());
}

// Who opened each link (src/spp_direction.hpp): Android Auto links are opened by the phone (a GAP ServiceRequest
// comes first), BMW Apps links (MyBMW / BMW Connected / AAIdrive) by the car. Once this car has shown that (an Android
// Auto reply on a phone-opened link; remembered in <data dir>/spp-model), car-opened links are never read or written:
// the car's A4AHandler keeps them. NBT_SPP_DIRECTION: 0 off, 1 always, 2 learn first (BMW/MINI default; Toyota 0).
static const char* const kSppModelName = "spp-model";
static bool g_sppSeen[kSppNodes];      // node existed at the last scan
static bool g_sppPhone[kSppNodes];     // ... and the phone opened it
static bool g_sppCarOwned[kSppNodes];  // ... the car opened it and the rule applies: leave it alone until it is gone

static void saveSppModel(int model) {
    nbt::makeDataDir();
    const nbt::FilePath path = nbt::dataFile(kSppModelName);
    FILE* f = fopen(path.c_str(), "w");
    if (!f) { printf("[Wireless] could not save %s: %s\n", path.c_str(), strerror(errno)); return; }
    fprintf(f, "%s\n", nbt::SppDirection::modelName((nbt::SppDirection::Model)model));
    fclose(f);
}

static void configureSppDirection() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    const nbt::CarConfig& cc = nbt::carConfig();
    const char* e = getenv("NBT_SPP_DIRECTION");
    int mode = (e && *e) ? atoi(e) : (cc.bmw ? 2 : 0);
    if (mode < 0 || mode > 2) mode = 2;
    const char* w = getenv("NBT_SPP_DIRECTION_WINDOW_S");
    int win = (w && *w) ? atoi(w) : 15;
    int model = nbt::SppDirection::kUnknown;
    const nbt::FilePath path = nbt::dataFile(kSppModelName);
    FILE* f = fopen(path.c_str(), "r");
    if (f) {
        char buf[32] = { 0 };
        if (fgets(buf, sizeof(buf), f)) model = nbt::SppDirection::parseModel(buf);
        fclose(f);
    }
    nbt::sppDirConfigure(mode, win > 0 ? (uint32_t)win : 15u, model);
    if (mode == 0) return;
    printf("[Wireless] Bluetooth link direction check %s (NBT_SPP_DIRECTION=%d, model '%s' from %s): Android Auto links "
           "are opened by the phone; links the car opens itself are its BMW Apps link (MyBMW / BMW Connected / "
           "AAIdrive)%s\n", mode == 1 ? "on" : "learning", mode, nbt::SppDirection::modelName((nbt::SppDirection::Model)model),
           path.c_str(), nbt::sppDirGate() ? " and are left to the car" : "; they are left to the car once Android Auto "
           "has answered on a phone-opened link");
}

// A link we handled ended: update the learned model. spoke = an Android Auto frame came back.
static void noteSppDirection(const char* path, bool spoke) {
    int i = -1;
    if (!path || sscanf(path, "/dev/btspp%d", &i) != 1 || i < 0 || i >= kSppNodes) return;
    int m = nbt::sppDirLinkResult(g_sppPhone[i], spoke);
    if (m < 0) return;
    if (m == nbt::SppDirection::kPhoneOpensAa)
        printf("[Wireless] Android Auto answered on a link the phone opened: from now on links the car opens itself "
               "(its BMW Apps link: MyBMW / BMW Connected / AAIdrive) are left to the car\n");
    else
        printf("[Wireless] Android Auto answered on a link the car opened: the direction check is switched off on this "
               "car (delete %s to learn again)\n", nbt::dataFile(kSppModelName).c_str());
    saveSppModel(m);
}

static int sppIndex(const char* path) {
    int i = -1;
    if (!path || sscanf(path, "/dev/btspp%d", &i) != 1 || i < 0 || i >= kSppNodes) return -1;
    return i;
}

// A link ended without a session. spoke = the peer sent at least one Android Auto wireless frame.
static void noteSppLinkEnd(const char* path, bool spoke) {
    int i = sppIndex(path);
    if (i < 0) return;
    if (!spoke && g_sppSilence.limit() > 0)
        printf("[Wireless] %s never answered like Android Auto (strike %d of %d)\n", path, g_sppSilence.strikes(i) + 1,
               g_sppSilence.limit());
    if (g_sppSilence.onLinkEnd(i, spoke, monoSecs()))
        printf("[Wireless] leaving %s alone for %u s: it is most likely MyBMW / BMW Connected (the link AAIdrive uses), "
               "and Android Auto setup messages would break it\n", path, g_sppSilence.holdSeconds());
}

static int openSppNode(const char* pinned, char* path, size_t pathLen) {
    if (pinned) {
        snprintf(path, pathLen, "%s", pinned);
        return open(path, O_RDWR);
    }
    configureSppSilence();
    const uint32_t now = monoSecs();
    int fd = -1;
    for (int i = 0; i < kSppNodes; ++i) {
        char p[32];
        snprintf(p, sizeof(p), "/dev/btspp%d", i);
        if (access(p, F_OK) != 0) {
            if (g_sppForeign[i] || g_sppSilence.onHold(i, now) || g_sppCarOwned[i])
                printf("[Wireless] %s is gone; it will be tried again when it comes back\n", p);
            g_sppForeign[i] = false;
            g_sppSilence.nodeGone(i);
            g_sppSeen[i] = g_sppPhone[i] = g_sppCarOwned[i] = false;
            continue;
        }
        if (!g_sppSeen[i]) {   // new link: who opened it?
            g_sppSeen[i] = true;
            std::string svc;
            g_sppPhone[i] = nbt::sppDirTakePhoneOpened(&svc);
            if (nbt::sppDirMode() != 0) {
                if (g_sppPhone[i])
                    printf("[Wireless] %s appeared: opened by the phone (ServiceRequest '%s'), so it can be Android "
                           "Auto\n", p, svc.c_str());
                else
                    printf("[Wireless] %s appeared: opened by the car (no ServiceRequest from the phone just before; %u "
                           "seen so far), so it is the car's BMW Apps link (MyBMW / BMW Connected / AAIdrive)%s\n", p,
                           nbt::sppDirRequests(), nbt::sppDirGate() ? ": leaving it to the car" : "");
                g_sppCarOwned[i] = !g_sppPhone[i] && nbt::sppDirGate();
            }
        }
        if (g_sppSilence.releaseIfExpired(i, now))
            printf("[Wireless] hold on %s is over: trying it again\n", p);
        if (g_sppForeign[i] || g_sppSilence.onHold(i, now) || g_sppCarOwned[i] || fd >= 0) continue;
        fd = open(p, O_RDWR);
        if (fd >= 0) snprintf(path, pathLen, "%s", p);
    }
    if (fd < 0) { snprintf(path, pathLen, "/dev/btspp0"); errno = ENOENT; }
    return fd;
}

static void markSppForeign(const char* path) {
    int i = -1;
    if (sscanf(path, "/dev/btspp%d", &i) == 1 && i >= 0 && i < kSppNodes) g_sppForeign[i] = true;
    printf("[Wireless] releasing %s (another app's Bluetooth link) and looking for the Android Auto one\n", path);
}

static bool cpLiveRetune() {
    const char* e = getenv("NBT_CP_LIVE_RETUNE");
    return nbt::VideoManager::cpHandoff() && !(e && e[0] == '0');
}

static nbt::TcpServer* g_tcp = NULL;           // set once the listener runs (wireless recovery re-creates it)
static nbt::UsbAccessory* g_usb = NULL;        // set while Android Auto over USB runs (NBT_USB=1)
static const uint32_t kUsbByeWaitMs = 500;     // of the 3 s before the iDrive app sends SIGTERM after 'quit'
// Full yield to CarPlay (v1.9.48, issue #156): when CarPlay takes the screen while an Android Auto session is still open,
// nbt-aad ends the session and stops, instead of handing CarPlay its decoder context with CarPlay's settings. Once
// Android Auto has run, CarPlay plays through OUR context, and CarPlay's video window was created inside our hidden
// window group (vis 0): a black CarPlay until the head unit restarted (#156 log: "mm-renderer's video window joined our
// group"). Stopping takes the session, the decoder context, our windows and the group with it, so CarPlay starts from
// the state it has with no Android Auto. The Android Auto entry starts nbt-aad again.
// Since v1.9.50-cpdetach the factory context is no longer destroyed - only detached while Android Auto has the decoder,
// and re-attached when nbt-aad stops (VideoManager::detachFactoryContext / reattachFactoryContext).
// v1.9.57-cpcompat: all of it only with the "CarPlay compatibility" Settings checkbox (nbt_env.hpp cpCompatEnabled());
// NBT_CP_YIELD=1 / 0 in nbt-aad.env wins for the yield.
static bool cpYieldEnabled() { return nbt::cpYieldOn(); }
static nbt::BluetoothManager* g_btMgr = NULL;   // set once the AA Bluetooth service registration is under way

static uint32_t monoSecs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec;
}

// 1 = the interface has an IPv4 address, 0 = it has none or does not exist (the car's Wi-Fi access point is off).
static int ifaceHasIpv4(const char* ifn) {
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return -1;
    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, ifn, sizeof(ifr.ifr_name) - 1);
    int up = 0;
    if (ioctl(s, SIOCGIFADDR, &ifr) == 0) {
        const sockaddr_in* sin = reinterpret_cast<const sockaddr_in*>(&ifr.ifr_addr);
        up = (sin->sin_family == AF_INET && sin->sin_addr.s_addr != 0) ? 1 : 0;
    }
    close(s);
    return up;
}

// Ignition off/on while the head unit stays up (it only shuts down ~10 min after ignition off) switches the car's
// Wi-Fi access point off and on again under a daemon that keeps running. Car reports 2026-10-29 (F31, Supra): after
// that the phone takes the Wi-Fi details over Bluetooth but never connects, until Force Stop + Start, i.e. until
// a new process runs 'pfctl -d' and opens a new listening socket. Redo both here.
// DIRECT mode, nbt-aad's own passphrase (wfd_own.hpp): set once per daemon start through the car's connection
// manager, and again after the car switched its Wi-Fi off and on under us (it may then run its own group again).
static volatile bool g_wfdOwnApplied = false;   // also read by wfdWatchThread
static volatile uint32_t g_wfdOwnAt = 0;        // when it was applied (monoSecs)
static volatile bool g_wfdOwnLost = false;      // wfdWatchThread: the car took the group back -> set ours again
static const int kWfdOwnMaxFailsWithFile = 3;   // NBT_WFD_OWN_PASS=1 on a car whose WFDPass.conf works: then stop
static uint32_t g_wfdOwnTried = 0;     // last attempt (monoSecs), 0 = never
static int g_wfdOwnFails = 0;
static nbt::ApInfo g_wfdOwnAp;
static std::string g_wfdOwnPath;
static const int kWfdOwnRetrySec = 30;

static bool wfdOwnMode() {
    return nbt::altWifiMode() == nbt::ALT_WIFI_DIRECT && nbt::wfdOwnPassMode() != nbt::WFD_OWN_NEVER;
}

// True when the group runs with our passphrase (g_wfdOwnAp). Once set it is used for the rest of the run (the car's
// group then runs on it). Before that, NBT_WFD_OWN_PASS=auto leaves a car with a usable WFDPass.conf alone. Tries at
// most every kWfdOwnRetrySec.
static bool ensureWfdOwn() {
    if (!wfdOwnMode()) return false;
    if (g_wfdOwnLost) {
        // Never while a session runs: the wireless thread only calls this between sessions.
        g_wfdOwnLost = false;
        g_wfdOwnApplied = false;
        g_wfdOwnTried = 0;
        printf("[WfdOwn] the car took the Wi-Fi Direct group back (see the watch line above): setting nbt-aad's "
               "passphrase again\n");
    }
    if (g_wfdOwnApplied) return true;
    bool carUsable = false;
    {
        nbt::ApInfo carAp;
        std::string carPath;
        carUsable = nbt::loadWfdAp(nbt::wfdPassPaths(), nbt::wfdPassPathCount(), carAp, carPath, true);
        const nbt::WfdOwnPassMode om = nbt::wfdOwnPassMode();
        static int s_logged = -1;   // once per decision, not on every 10 s check
        const int decision = nbt::wfdOwnPassDecide(om, carUsable) ? 1 : 0;
        if (s_logged != decision) {
            s_logged = decision;
            printf("[WfdOwn] NBT_WFD_OWN_PASS=%s, car's WFDPass.conf %s: %s\n", nbt::wfdOwnPassModeName(om),
                   carUsable ? ("usable (" + carPath + ")").c_str() : "missing or unusable",
                   decision ? "setting nbt-aad's own passphrase on the group"
                            : "using the car's passphrase, the group is left alone");
        }
        if (!decision) return false;
    }
    if (carUsable && g_wfdOwnFails >= kWfdOwnMaxFailsWithFile) {
        // Each try switches the car's working group off and on: with a usable file, stop after a few.
        static bool s_capped = false;
        if (!s_capped) {
            s_capped = true;
            printf("[WfdOwn] %d tries failed and the car's WFDPass.conf works: not trying again this run, the car's "
                   "passphrase is used\n", g_wfdOwnFails);
        }
        return false;
    }
    uint32_t now = monoSecs();
    if (g_wfdOwnTried && now - g_wfdOwnTried < (uint32_t)kWfdOwnRetrySec) return false;
    g_wfdOwnTried = now ? now : 1;
    nbt::ApInfo ap;
    std::string path;
    if (nbt::applyWfdOwnPass(ap, path)) {
        g_wfdOwnAp = ap;
        g_wfdOwnPath = "nbt-aad's own passphrase (" + path + ")";
        g_wfdOwnApplied = true;
        g_wfdOwnAt = monoSecs();
        g_wfdOwnFails = 0;
        printf("[WfdOwn] Wi-Fi Direct group '%s' runs with nbt-aad's passphrase: the phone is offered that\n",
               ap.ssid.c_str());
    } else {
        ++g_wfdOwnFails;
        printf("[WfdOwn] could not set nbt-aad's passphrase (try %d): %s, trying again in %d s "
               "(NBT_WFD_OWN_PASS=0 = never)\n", g_wfdOwnFails,
               nbt::loadWfdAp(nbt::wfdPassPaths(), nbt::wfdPassPathCount(), ap, path, true)
                   ? "using the car's WFDPass.conf meanwhile" : "no usable WFDPass.conf either",
               kWfdOwnRetrySec);
    }
    fflush(stdout);
    return g_wfdOwnApplied;
}

// Does the car take nbt-aad's Wi-Fi Direct group back (CarPlay start, Wi-Fi off/on in the iDrive menu, its own timers)?
// Runs beside everything else, also during a session: logs a baseline once the group is ours, then every change
// (wfd_own.hpp wfdWatchVerdict), and a "still ours" line every 5 minutes. A change marks the group lost; the wireless
// thread sets our passphrase again before the next phone link (never in the middle of a session).
static void* wfdWatchThread(void*) {
    const int every = nbt::wfdWatchSec();
    printf("[WfdOwn] watching the Wi-Fi Direct group every %d s once nbt-aad's passphrase is set (NBT_WFD_WATCH_S, 0 = "
           "off)\n", every);
    nbt::WfdWatchState base;
    bool haveBase = false;
    uint32_t baseFor = 0, baseAt = 0, lastStill = 0;
    bool failLogged = false;
    unsigned tick = 0;
    const unsigned kGcfEvery = 6;   // the connection manager every 6th check (~2 min at 20 s), pidin + stat every check
    while (g_running) {
        for (int i = 0; i < every && g_running; ++i) sleep(1);
        if (!g_running) break;
        if (!g_wfdOwnApplied) { haveBase = false; continue; }
        const uint32_t appliedAt = g_wfdOwnAt;
        if (monoSecs() - appliedAt < 15) continue;   // our own enable: dhcpd still settling
        nbt::WfdWatchState st;
        bool gcf = !haveBase || baseFor != appliedAt || (++tick % kGcfEvery) == 0;
        if (!gcf && nbt::wfdOwnStatus(st, false) && !nbt::wfdWatchVerdict(base, st).empty())
            gcf = true;   // something changed: ask the connection manager too, for the log line
        if (gcf && !nbt::wfdOwnStatus(st, true)) {
            if (!failLogged) printf("[WfdOwn] watch: the status check could not run (skipped until it does)\n");
            failLogged = true;
            continue;
        }
        failLogged = false;
        const uint32_t now = monoSecs();
        if (!haveBase || baseFor != appliedAt) {
            base = st;
            haveBase = true;
            baseFor = appliedAt;
            baseAt = lastStill = now;
            printf("[WfdOwn] [%9.3f] watch: baseline: Wi-Fi Direct %s, group '%s', dhcpd on wfd0 pid %ld, %s\n", upSec(),
                   st.on == 1 ? "on" : st.on == 0 ? "OFF" : "unknown", st.ssid.c_str(), st.dhcpdPid,
                   st.carFile.empty() ? "no WFDPass.conf" : ("WFDPass.conf " + st.carFile).c_str());
            fflush(stdout);
            continue;
        }
        std::string why = nbt::wfdWatchVerdict(base, st);
        if (!why.empty()) {
            printf("[WfdOwn] [%9.3f] watch: %s, %u s after nbt-aad set its passphrase (session %s): the car may be "
                   "running its own passphrase again%s\n", upSec(), why.c_str(), (unsigned)(now - appliedAt),
                   g_sessionActive ? "running" : "not running",
                   g_sessionActive ? "; ours is set again after this session" : "; ours is set again before the next link");
            g_wfdOwnLost = true;
            haveBase = false;
        } else if (now - lastStill >= 300) {
            lastStill = now;
            printf("[WfdOwn] [%9.3f] watch: still nbt-aad's group for %u s (Wi-Fi Direct on, dhcpd pid %ld unchanged, "
                   "session %s)\n", upSec(), (unsigned)(now - baseAt), st.dhcpdPid,
                   g_sessionActive ? "running" : "not running");
        }
        fflush(stdout);
    }
    return NULL;
}

static void recoverWifiPath(const char* why) {
    // The car may have started its own Wi-Fi Direct group again: set ours again at the next link. Not within 60 s of
    // our own WFD_disable/enable, which can make wfd0 look switched off and on.
    if (g_wfdOwnApplied && monoSecs() - g_wfdOwnAt > 60) {
        g_wfdOwnApplied = false;
        g_wfdOwnTried = 0;
        printf("[WfdOwn] %s: nbt-aad's passphrase is set again before the next phone link\n", why);
    }
    if (nbt::envFlag("NBT_KEEP_PF") != 1) {
        int rc = system("pfctl -d");
        printf("[Wireless] %s: 'pfctl -d' returned %d (%s)\n", why, rc,
               rc == 0 ? "the packet filter was ON again and is now off" : "packet filter already off");
    }
    if (g_tcp) g_tcp->requestRebind(why);
    fflush(stdout);
}

// The car's Wi-Fi hotspot config: NBT_AP_CFG, else iap2.cfg / iap2_Wifi.cfg. Cars without CarPlay (no Wi-Fi hotspot)
// have none, and then there is nothing a phone could be told over Bluetooth.
static const int kApCfgRecheckSec = 10;

static bool apConfigPresent(const char* cfg) {
    // DIRECT (checkbox or NBT_ALT_WIFI): the Wi-Fi Direct group counts as a usable Wi-Fi even when the car has no CarPlay
    // hotspot config at all (cars without the CarPlay licence). Quiet: this runs every kApCfgRecheckSec.
    nbt::AltWifiMode m = nbt::altWifiMode();
    if (m != nbt::ALT_WIFI_CARPLAY) {
        // nbt-aad's own passphrase needs no WFDPass.conf at all (cars that never wrote one).
        if (ensureWfdOwn()) return true;
        nbt::ApInfo wfd;
        std::string used;
        if (nbt::loadWfdAp(nbt::wfdPassPaths(), nbt::wfdPassPathCount(), wfd, used, true)) return true;
        if (m == nbt::ALT_WIFI_DIRECT) return false;
    }
    if (cfg) {
        nbt::ApInfo ap;
        return nbt::loadCarPlayApConfig(cfg, ap, true);
    }
    return !nbt::collectApCandidates(nbt::kApCfgPaths, nbt::kApCfgPathCount).empty();
}

static void logNoApConfig(const char* cfg) {
    if (nbt::altWifiMode() == nbt::ALT_WIFI_DIRECT) {
        nbt::WfdMissing m = g_wfdMissing ? (nbt::WfdMissing)g_wfdMissing : nbt::WFD_MISSING_PASS;
        printf("[Wireless] %s: NBT_ALT_WIFI=DIRECT has no CarPlay fallback, so wireless Android Auto is unavailable, "
               "Bluetooth links are left alone; checking again every %d s\n",
               nbt::wfdMissingText(m, g_wfdOwnFails > 0).c_str(), kApCfgRecheckSec);
    } else
        printf("[Wireless] no Wi-Fi hotspot config (%s): wireless Android Auto is unavailable, Bluetooth links are "
               "left alone; checking again every %d s. A car without the CarPlay hotspot (no CarPlay licence) can use "
               "its Wi-Fi Direct group: tick \"Use WiFi Direct Network\" in Settings\n",
               cfg ? cfg : "iap2.cfg / iap2_Wifi.cfg", kApCfgRecheckSec);
}

// One Wi-Fi the phone may be offered. File-scope (not inside wirelessThread) because GCC 4.4.2 rejects a local
// type as a std::vector argument even under -std=gnu++0x.
struct ApChoice {
    nbt::ApInfo ap;
    std::string path;
    const char* ifn;
    bool direct;
};

// The Wi-Fi Direct passphrase is printed once per value (not per link attempt): it is decoded from the car's own
// WFDPass.conf, so it can be typed into a phone's Wi-Fi settings by hand - that is how a DIRECT join gets checked
// without the daemon getting it right first.
static void logWfdAp(const nbt::ApInfo& ap, const std::string& path, std::string& shown) {
    char tag[512];
    snprintf(tag, sizeof(tag), "%s|%s|%s", path.c_str(), ap.ssid.c_str(), ap.key.c_str());
    if (shown == tag) return;
    shown = tag;
    printf("[Wireless] Wi-Fi Direct AP: ssid='%s', passphrase from %s: '%s' (%u chars, decoded; type it into the "
           "phone's Wi-Fi settings to join the group by hand)\n",
           ap.ssid.c_str(), path.c_str(), ap.key.c_str(), (unsigned)ap.key.size());
}

static void* wirelessThread(void*) {
    const char* pinned = getenv("NBT_BTSPP_DEV");
    if (pinned && !*pinned) pinned = NULL;
    char devBuf[64];
    const char* dev = devBuf;
    // AP config: NBT_AP_CFG pins one file. Otherwise iap2.cfg (which Connectivity keeps in sync with the live AP)
    // is used, iap2_Wifi.cfg only as a fallback: when the phone takes the AP info but never joins the Wi-Fi
    // (wrong passphrase) twice, the next distinct passphrase is offered.
    const char* cfg = getenv("NBT_AP_CFG");
    if (cfg && !*cfg) cfg = NULL;
    int apIdx = 0, apNoJoin = 0;
    std::string apShown;
    const char* ifn = getenv("NBT_AP_IF");
    if (!ifn || !*ifn) ifn = "uap0";
    const char* wfdIfn = getenv("NBT_WFD_IF");
    if (!wfdIfn || !*wfdIfn) wfdIfn = "wfd0";
    // NBT_ALT_WIFI: which Wi-Fi the phone is offered (see alt_wifi.hpp). CARPLAY unset = the behaviour of every
    // earlier build.
    const nbt::AltWifiMode altMode = nbt::altWifiMode();
    printf("[Wireless] Wi-Fi source: %s (%s; NBT_ALT_WIFI=%s): %s\n", nbt::altWifiName(altMode), nbt::altWifiSource(),
           getenv("NBT_ALT_WIFI") && *getenv("NBT_ALT_WIFI") ? getenv("NBT_ALT_WIFI") : "(unset)",
           altMode == nbt::ALT_WIFI_DIRECT
               ? "the car's Wi-Fi Direct group only, no CarPlay fallback"
               : "the CarPlay hotspot only, no Wi-Fi Direct fallback");
    if (nbt::altWifiRetiredBoth(getenv("NBT_ALT_WIFI")))
        printf("[Wireless] NBT_ALT_WIFI=BOTH is no longer an option (v1.9.37): using the CarPlay hotspot. Tick \"Use "
               "WiFi Direct Network\" (or NBT_ALT_WIFI=DIRECT) for the Wi-Fi Direct group\n");
    // Watch the interface of the source offered (CARPLAY: the hotspot; DIRECT: wfd0).
    const char* pollIfn = altMode == nbt::ALT_WIFI_DIRECT ? wfdIfn : ifn;

    int apState = -1;           // ifn: -1 unknown, 0 no IP (access point off), 1 has an IP
    int apPoll = 0;
    // No Android Auto Bluetooth link for a while although the phone may be connected over Bluetooth (MINI F60:
    // cold start, and after the head unit slept): register the Bluetooth service again, as Restart does.
    nbt::SppReregTimer rereg;
    rereg.configure(nbt::sppReregBaseSec());
    if (rereg.enabled()) {
        printf("[Wireless] while no phone opens the Android Auto Bluetooth link, the Bluetooth service is registered "
               "again (like Restart does) every %d s for %d s, then every %d s (NBT_SPP_REREG_S=0 turns this off)\n",
               nbt::sppReregBaseSec(), nbt::kSppReregFastPhaseSec,
               nbt::sppReregIntervalSec(1 << 20, nbt::sppReregBaseSec()));
        if (nbt::sppReregHoldSec() > 0)
            printf("[Wireless] held for %d s after each SPP request from the phone (it retries by itself), with one "
                   "re-registration per %d s of continuous hold (NBT_SPP_REREG_HOLD_S=0 = no hold)\n",
                   nbt::sppReregHoldSec(), nbt::kSppHoldCapSec);
        else
            printf("[Wireless] no hold while the phone asks (NBT_SPP_REREG_HOLD_S=0)\n");
    } else
        printf("[Wireless] automatic Bluetooth service re-registration off (NBT_SPP_REREG_S=0)\n");
    bool idleWait = false; g_btIdleSince = 0;      // waiting for a link; the re-registration timer runs from when this started
    uint32_t idleStart = 0;
    int apCfgState = -1;        // Wi-Fi hotspot config: -1 not checked yet, 0 none, 1 present
    uint32_t apCfgChecked = 0;
    bool usbHeld = false;       // a phone is on the USB cable (NBT_USB=1): wireless steps aside
    while (g_running) {
        // Nothing to do while a projection session is running; re-arm after it ends.
        if (g_sessionActive) { idleWait = false; g_btIdleSince = 0; sleep(1); continue; }

        // Watch the access point while idle (every ~2 s): when it comes back after being off, the car was switched
        // off and on again under us -> refresh the firewall and the listener before the phone tries again.
        if ((apPoll++ % 4) == 0) {
            int st = ifaceHasIpv4(pollIfn);
            if (st >= 0 && st != apState) {
                if (st == 0) printf("[Wireless] %s has no IP address: the car's Wi-Fi access point is off\n", pollIfn);
                else if (apState == 0) {
                    recoverWifiPath("the car's Wi-Fi access point came back");
                    idleWait = false; g_btIdleSince = 0;   // the car woke up: start the re-registration schedule from its first step
                }
                apState = st;
            }
        }

        // A phone on the USB cable gets Android Auto over USB: leave the Bluetooth links alone, as without a hotspot
        // config, so it is not also handed the Wi-Fi (its wireless connection would be refused by startSession()).
        nbt::UsbAccessory* usb = g_usb;
        bool usbPhone = usb && usb->phonePresent();
        if (usbPhone != usbHeld) {
            printf("[Wireless] %s\n", usbPhone ? "phone on the USB cable: Bluetooth links are left alone while it is"
                                                 " plugged in"
                                               : "no phone for USB any more (unplugged, or USB gave up on it): "
                                                 "wireless Android Auto available");
            usbHeld = usbPhone;
        }
        if (usbPhone) { idleWait = false; g_btIdleSince = 0; usleep(500000); continue; }

        // No Wi-Fi hotspot config: do not open the phone's Bluetooth links (we would only close them again) and do
        // not re-register the Bluetooth service; look for the config again every kApCfgRecheckSec.
        if (apCfgState != 1) {
            uint32_t now = monoSecs();
            if (apCfgState < 0 || now - apCfgChecked >= (uint32_t)kApCfgRecheckSec) {
                apCfgChecked = now;
                int st = apConfigPresent(cfg) ? 1 : 0;
                if (st == 0 && apCfgState < 0) logNoApConfig(cfg);
                if (st == 1 && apCfgState == 0) printf("[Wireless] Wi-Fi hotspot config found: wireless Android Auto available\n");
                apCfgState = st;
                g_apCfgState = st;
            }
            if (apCfgState != 1) { idleWait = false; g_btIdleSince = 0; usleep(500000); continue; }
        }

        // The SPP node only exists while the phone's Bluetooth link is up: poll for it first and
        // only then read the AP config (keeps the log quiet while idle).
        int fd = openSppNode(pinned, devBuf, sizeof(devBuf));
        if (fd < 0) {
            static int quiet = 0;
            if ((quiet++ % 30) == 0)
                printf("[Wireless] [%9.3f] waiting for %s (%s)\n", upSec(), dev, strerror(errno));
            uint32_t now = monoSecs();
            if (!idleWait) { idleWait = true; idleStart = now; rereg.reset(now); g_btIdleSince = now ? now : 1; }
            else if (g_btMgr && rereg.enabled()) {
                // Held while the phone asks for the link: checked BEFORE due(), so held time does not use up the
                // 5 s steps of the schedule (the next round after the hold is still a short one).
                unsigned ago = 0;
                static uint32_t heldSince = 0;   // start of the current continuous hold (0 = not holding)
                bool capRound = false;
                if (nbt::sppPhoneAsking(&ago)) {
                    if (!heldSince) heldSince = now ? now : 1;
                    if (!nbt::sppHoldCapDue(heldSince, now)) {
                        static unsigned held = 0;
                        static uint32_t lastNote = 0;
                        if (held++ == 0 || now - lastNote >= 30) {
                            lastNote = now;
                            printf("[Wireless] [%9.3f] the phone asked for the Android Auto Bluetooth link %u s ago: not "
                                   "re-registering the service under it (it retries by itself)\n", upSec(), ago);
                        }
                        usleep(500000);
                        continue;
                    }
                    heldSince = now ? now : 1;   // the next capped round after another kSppHoldCapSec
                    capRound = true;
                    printf("[Wireless] [%9.3f] held for %d s while the phone keeps asking: one re-registration anyway\n",
                           upSec(), nbt::kSppHoldCapSec);
                } else {
                    heldSince = 0;
                }
                if (!capRound && !rereg.due(now)) { usleep(500000); continue; }
                char why[96];
                snprintf(why, sizeof(why), "no Android Auto Bluetooth link for %u s (try %d)",
                         (unsigned)(now - idleStart), rereg.attempts());
                g_btMgr->reregister(why);
                if (rereg.nextIntervalSec() != nbt::sppReregIntervalSec(rereg.attempts() - 1, nbt::sppReregBaseSec()))
                    printf("[Wireless] still no Android Auto Bluetooth link: re-registering every %d s from now on\n",
                           rereg.nextIntervalSec());
            }
            usleep(500000);
            continue;
        }
        idleWait = false; g_btIdleSince = 0;
        // Which Wi-Fi this link is offered (NBT_ALT_WIFI, alt_wifi.hpp):
        //   CARPLAY  the car's hotspot from iap2.cfg (iap2_Wifi.cfg as a second passphrase), no DIRECT fallback
        //   DIRECT   the car's Wi-Fi Direct group only, no hotspot fallback
        std::vector<ApChoice> directChoices;   // the Wi-Fi Direct group (wfd0)
        std::vector<ApChoice> cpChoices;       // the CarPlay hotspot (iap2.cfg / iap2_Wifi.cfg)
        if (altMode != nbt::ALT_WIFI_CARPLAY) {
            nbt::ApInfo wfd;
            std::string used;
            // DIRECT: nbt-aad's own passphrase first (wfd_own.hpp); the car's WFDPass.conf only when that failed.
            bool ownUsed = altMode == nbt::ALT_WIFI_DIRECT && ensureWfdOwn();
            if (ownUsed) {
                ApChoice c;
                c.ap = g_wfdOwnAp;
                c.path = g_wfdOwnPath;
                c.ifn = wfdIfn;
                c.direct = true;
                directChoices.push_back(c);
            }
            // Quiet here: logWfdAp() prints the passphrase once per value, not on every link attempt.
            bool havePass = !ownUsed && nbt::loadWfdAp(nbt::wfdPassPaths(), nbt::wfdPassPathCount(), wfd, used, true);
            std::string wfdSsid, ladderSsid, cmSsid, ssidFrom;
            bool haveSsid = false;
            if (!ownUsed && havePass) {
                const bool ladderOk = nbt::resolveWfdSsid(wfdIfn, ladderSsid);
                if (!ladderOk) nbt::wfdSsidFromConnMngr(cmSsid);
                const char* derived = getenv("NBT_WFD_DERIVED_SSID");
                haveSsid = nbt::wfdPickSsid(ladderOk, ladderSsid, cmSsid, wfdSsid, ssidFrom, derived ? derived : "");
                if (haveSsid && !ladderOk && cmSsid.empty()) {
                    static std::string shown;
                    if (shown != wfdSsid) {
                        shown = wfdSsid;
                        printf("[Wireless] Wi-Fi Direct SSID: '%s' (%s)\n", wfdSsid.c_str(), ssidFrom.c_str());
                    }
                }
            }
            g_wfdMissing = ownUsed ? nbt::WFD_MISSING_NOTHING : nbt::wfdMissing(havePass, havePass && haveSsid);
            if (ownUsed) {
                // the group is in directChoices already
            } else if (havePass && haveSsid) {
                wfd.ssid = wfdSsid;
                ApChoice c;
                c.ap = wfd;
                c.path = used;
                c.ifn = wfdIfn;
                c.direct = true;
                directChoices.push_back(c);
            } else if (havePass) {
                printf("[Wireless] Wi-Fi Direct: no SSID for %s (head unit and the car's connection manager), skipping "
                       "the DIRECT group on this link (NBT_WFD_SSID pins one)\n", wfdIfn);
            } else {
                printf("[Wireless] Wi-Fi Direct: no usable passphrase file (%s), skipping the DIRECT group on this "
                       "link\n", nbt::wfdPassPaths()[0]);
            }
            if (altMode == nbt::ALT_WIFI_DIRECT) {
                // Logged once, for the car log; a normal Wi-Fi join uses the passphrase above, not the PIN.
                static bool wpsShown = false;
                std::string pin, pinPath;
                if (!wpsShown && nbt::loadWfdWpsPin(nbt::wfdWpsPaths(), nbt::wfdWpsPathCount(), pin, pinPath))
                    wpsShown = true;
            }
        }
        if (altMode != nbt::ALT_WIFI_DIRECT) {
            if (cfg) {
                nbt::ApInfo a;
                if (!nbt::loadCarPlayApConfig(cfg, a)) {
                    if (directChoices.empty()) {
                        close(fd);
                        logNoApConfig(cfg);
                        apCfgState = 0;
                        g_apCfgState = 0;
                        apCfgChecked = monoSecs();
                        continue;
                    }
                } else {
                    ApChoice c;
                    c.ap = a;
                    c.path = cfg;
                    c.ifn = ifn;
                    c.direct = false;
                    cpChoices.push_back(c);
                }
            } else {
                std::vector<nbt::ApCandidate> cands =
                    nbt::collectApCandidates(nbt::kApCfgPaths, nbt::kApCfgPathCount);
                for (size_t i = 0; i < cands.size(); ++i) {
                    ApChoice c;
                    c.ap = cands[i].ap;
                    c.path = cands[i].path;
                    c.ifn = ifn;
                    c.direct = false;
                    cpChoices.push_back(c);
                }
            }
        }
        // One source per run: the hotspot candidates (CARPLAY) or the DIRECT group (DIRECT), never the other.
        std::vector<ApChoice> choices = nbt::altWifiPrefersCarplay() ? cpChoices : directChoices;
        if (choices.empty()) {
            close(fd);
            logNoApConfig(cfg);
            apCfgState = 0;
            apCfgChecked = monoSecs();
            continue;
        }
        const size_t apCount = choices.size();
        const ApChoice& chosen = choices[(size_t)apIdx % apCount];
        nbt::ApInfo ap = chosen.ap;
        const std::string apPath = chosen.path;
        if (chosen.direct) {
            logWfdAp(ap, apPath, apShown);
        } else {
            char tag[400];
            snprintf(tag, sizeof(tag), "%s|%s|%u", apPath.c_str(), ap.ssid.c_str(), (unsigned)(apIdx % apCount));
            if (apShown != tag) {
                apShown = tag;
                printf("[Wireless] CarPlay AP: ssid='%s', passphrase from %s (%u of %u distinct)\n", ap.ssid.c_str(),
                       apPath.c_str(), (unsigned)(apIdx % apCount) + 1, (unsigned)apCount);
            }
        }
        nbt::fillApNetworkInfo(chosen.ifn, ap);
        if (ap.ip.empty()) {
            printf("[Wireless] no IP on %s, retry\n", chosen.ifn);
            close(fd);
            sleep(5);
            continue;
        }
        // Make the serial device a completely transparent 8-bit stream (no line editing, no signal
        // characters, no flow control, no CR/NL or parity/break mangling). Log what the driver says.
        struct termios tio;
        if (tcgetattr(fd, &tio) == 0) {
            printf("[Wireless] termios before: iflag=0x%x oflag=0x%x cflag=0x%x lflag=0x%x\n",
                   (unsigned)tio.c_iflag, (unsigned)tio.c_oflag, (unsigned)tio.c_cflag, (unsigned)tio.c_lflag);
            tio.c_iflag = 0;
            tio.c_oflag = 0;
            tio.c_lflag = 0;
            tio.c_cflag &= ~(CSIZE | PARENB);
            tio.c_cflag |= CS8 | CREAD | CLOCAL;
            for (int i = 0; i < NCCS; ++i) tio.c_cc[i] = 0;
            tio.c_cc[VMIN] = 1;
            tio.c_cc[VTIME] = 0;
            int rc = tcsetattr(fd, TCSANOW, &tio);
            struct termios chk;
            if (tcgetattr(fd, &chk) == 0)
                printf("[Wireless] termios set rc=%d now: iflag=0x%x oflag=0x%x cflag=0x%x lflag=0x%x\n", rc,
                       (unsigned)chk.c_iflag, (unsigned)chk.c_oflag, (unsigned)chk.c_cflag, (unsigned)chk.c_lflag);
        } else {
            printf("[Wireless] tcgetattr failed: %s (device left in its default mode!)\n", strerror(errno));
        }
        printf("[Wireless] [%9.3f] opened %s (fd %d), starting handshake\n", upSec(), dev, fd);
        g_btLink = 1;
        // Handshake style: the proactive one (AP info sent without waiting to be asked) is what worked
        // on the car (w5) and does not depend on reading the phone's WifiInfoRequest; on consecutive
        // failures rotate through the others. NBT_WPP_MODE=0/1/2 pins one.
        static int s_fails = 0;
        static const int kOrder[3] = { 2, 0, 1 };
        int mode = kOrder[s_fails % 3];
        const char* me = getenv("NBT_WPP_MODE");
        if (me && *me) mode = atoi(me);
        logStations("before handshake");
        bool ok = nbt::runWirelessHandshake(fd, ap, g_aaPort, 10000, mode);
        if (!ok && nbt::lastLinkForeign()) {
            g_btLink = 0;
            close(fd);
            if (!pinned) markSppForeign(dev);
            else { printf("[Wireless] NBT_BTSPP_DEV=%s is not an Android Auto link\n", pinned); sleep(5); }
            continue;
        }
        printf("[Wireless] handshake %s (mode %d)\n", ok ? "done: waiting for the phone to join the Wi-Fi and connect" : "FAILED", mode);
        if (!ok && !pinned) noteSppLinkEnd(dev, nbt::lastLinkSpokeWpp());
        if (!ok && !pinned) noteSppDirection(dev, nbt::lastLinkSpokeWpp());
        if (ok) {
            s_fails = 0;
            // Keep the Bluetooth link open and serviced (ping replies, repeated AP info requests) for
            // as long as the phone wants it: closing it early makes the phone abort the wireless setup.
            bool everActive = false;   // the wireless phone connected (a USB session does not count)
            bool toUsb = false;        // the phone was plugged in meanwhile: Android Auto continues over USB
            int tick = 0;
            while (g_running) {
                bool alive = nbt::wppService(fd, 1000, ap, g_aaPort);
                ++tick;
                if (wirelessSessionActive()) everActive = true;
                if (!alive && nbt::lastLinkForeign()) { if (!pinned) markSppForeign(dev); break; }
                if (!alive) {
                    printf("[Wireless] [%9.3f] Bluetooth link closed by the phone\n", upSec());
                    if (!g_sessionActive && !everActive && !nbt::lastLinkSpokeWpp())
                        printf("[Wireless] the other end never sent an Android Auto reply (no WifiStartResponse): this "
                               "Bluetooth link was probably another app's (e.g. BMW Connected / MyBMW), so Android Auto "
                               "never got the Wi-Fi details\n");
                    if (!g_sessionActive && !everActive && !pinned) noteSppLinkEnd(dev, nbt::lastLinkSpokeWpp());
                    break;
                }
                if (!everActive && g_usb && g_usb->phonePresent()) {
                    printf("[Wireless] phone on the USB cable: releasing the Bluetooth link, Android Auto goes over "
                           "USB\n");
                    toUsb = true;
                    break;
                }
                if (!g_sessionActive && (tick % 10) == 5) logStations("waiting for phone TCP connect");
                if (!everActive && !g_sessionActive && tick == nbt::kHintJoinWaitS && g_noJoinRun + 1 >= kNoJoinHintTries) {
                    g_noJoinAt = monoSecs();   // iDrive: re-pair now, not after the phone gives up (~36 s + retries)
                    printf("[Wireless] [%9.3f] phone took the Wi-Fi details %d s ago and has not connected: iDrive says "
                           "forget the phone in the car and pair again (it keeps trying)\n", upSec(), tick);
                }
                if (!everActive && tick > 90) { printf("[Wireless] phone did not connect within 90 s\n"); break; }
                if (everActive && !wirelessSessionActive()) { printf("[Wireless] session ended, releasing the Bluetooth link\n"); break; }
            }
            g_btLink = 0;
            close(fd);
            if (!pinned) noteSppDirection(dev, nbt::lastLinkSpokeWpp() || everActive);
            // A phone that joined the Wi-Fi usually drops Bluetooth before its TCP connect arrives: give it a
            // few seconds before counting this as a "never joined" try.
            if (toUsb) continue;       // not a failed wireless try: no recovery, no passphrase rotation
            const int joinWait = wifiJoinWaitS();
            for (int w = 0; !everActive && g_running && w < joinWait * 5; ++w) {
                if (wirelessSessionActive()) everActive = true;
                else usleep(200000);
            }
            if (!everActive) {
                ++g_noJoinRun;
                printf("[Wireless] phone did not connect within %d s of closing Bluetooth (%d of %d in a row before iDrive "
                       "suggests pairing again)\n", joinWait, g_noJoinRun, kNoJoinHintTries);
                if (g_noJoinRun >= kNoJoinHintTries)
                    g_noJoinAt = monoSecs();   // iDrive: "Phone not on Wi-Fi: forget phone in car, pair again"
                recoverWifiPath("phone took the Wi-Fi details but did not connect");
            } else {
                g_noJoinRun = 0;
            }
            if (everActive) {
                apNoJoin = 0;
            } else if (++apNoJoin >= 2) {
                apNoJoin = 0;
                if (!cfg && apCount > 1) {
                    printf("[Wireless] no TCP connection from the phone after 2 tries with the AP details from %s: "
                           "trying the next passphrase candidate\n", apPath.c_str());
                    ++apIdx;
                } else {
                    printf("[Wireless] no TCP connection from the phone after 2 tries with the AP details from %s "
                           "(not proof of a wrong passphrase: a dead listener or the packet filter look the same)\n",
                           apPath.c_str());
                }
            }
        } else {
            g_btLink = 0;
            close(fd);
            ++s_fails;
            // The phone closed a link that was already open without accepting the Wi-Fi start.
            // Drop and re-add the Android Auto Bluetooth service so the next try is a fresh registration.
            if (g_btMgr) g_btMgr->requestSppBounce();
            sleep(2);
        }
    }
    return NULL;
}

static void signalHandler(int sig) {
    (void)sig;       // printf is not async-signal-safe; main() reports the shutdown
    g_running = 0;   // session is stopped from main() (joining a thread in a signal handler can hang)
}

static bool startupStopRequested() { return g_running == 0; }

static void finishStartupStop(nbt::VideoManager* video = NULL) {
    // No audio/Bluetooth/transport has started at these cancellation points.
    if (video) video->stop();
    if (g_ctlFd >= 0) close(g_ctlFd);
    unlink(kUiStateFile);
    unlink(nbt::dataFile(kBootGuardName).c_str());
    printf("[Main] Startup cancelled; startup resources released, daemon stopped.\n");
    nbt::alog::stop(1500);   // RAM log written, USB copy fsync'd
    fflush(stdout);
    _exit(0);   // the detached control thread must not race static destructors
}

// ---- Car microphone -> phone (Assistant / voice search), AA channel 14 (audio/mic_uplink.hpp) -------------------
// Uplink conditioning (issue #386): the factory Siri-tuned uplink arrives 5-10 dB quieter than a phone mic and the
// Assistant then misses normal-volume speech. MicGain (audio/mic_gain.hpp) lifts it before it reaches the AA frames.
static nbt::MicGain g_micGain;
static int16_t g_micChunk[4096];   // 8192 bytes, the per-chunk limit postMicData accepts

static void onMicRequest(bool open, void* user) {
    (void)user;
    pushSlot(g_micQ, &g_micN, open ? 1 : 2);
    // Act on it in the next loop iteration, not up to 250 ms later: everything at the head of the uplink (matrix
    // scenario, capture start) delays the first word the Assistant can hear.
    g_mainWake = 1;
}

// Echo-cancelled mic chunk (capture thread): gain + limiter -> AA mic channel, then the level meter / dump while the
// phone has the mic open.
static void onMicData(const uint8_t* pcm_data, size_t size, void* user_data) {
    (void)user_data;
    // The capture keeps running between Assistant requests; the phone only hears what it asked for.
    if (!g_session.micOpen()) return;
    size_t n = size / 2;
    const size_t cap = sizeof(g_micChunk) / sizeof(g_micChunk[0]);
    if (n > cap) n = cap;
    if (n == 0) return;
    memcpy(g_micChunk, pcm_data, n * 2);
    nbt::MicChunkStats st;
    g_micGain.process(g_micChunk, n, &st);
    const uint8_t* out = reinterpret_cast<const uint8_t*>(g_micChunk);
    g_session.postMicData(out, n * 2);
    nbt::micLevelMeter(st, out, n * 2);
}

static void onVideoFrame(uint32_t frame_index, std::vector<uint8_t>& frame_data, size_t data_offset,
                         size_t nal_len, uint64_t pts, void* user_data) {
    // [VideoRate] (PR #66): phone video frames counted at the AA callback boundary, before queueing; one average every
    // five seconds, next to what the phone was asked for (NBT_VID_FPS, default 30) and the decoder rate.
    struct VideoRateProbe {
        uint64_t frames;
        struct timespec window_start;
        bool started;
        VideoRateProbe() : frames(0), started(false) {}
    };
    static VideoRateProbe probe;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    ++probe.frames;
    if (!probe.started) {
        probe.window_start = now;
        probe.started = true;
    } else {
        const double elapsed = (now.tv_sec - probe.window_start.tv_sec) +
                               (now.tv_nsec - probe.window_start.tv_nsec) / 1000000000.0;
        if (elapsed >= 5.0) {
            printf("[VideoRate] phone frames=%llu in %.2f s (%.1f fps), requested=%u fps, decoder %u fps\n",
                   (unsigned long long)probe.frames, elapsed, probe.frames / elapsed, nbt::videoRequestedFps(),
                   nbt::videoDecoderFps());
            probe.frames = 0;
            probe.window_start = now;
        }
    }
    nbt::VideoManager* video = reinterpret_cast<nbt::VideoManager*>(user_data);
    if (video) {
        // Feed raw H.264 slice straight into the car's hardware video decoder (/dev/name/local/mdev)
        video->postVideoFrame(frame_data, data_offset, nal_len, pts);
        video->onVideoFrameReceived(frame_index, nal_len);
    }
}

static void onCodecConfig(const uint8_t* config_data, size_t config_len, void* user_data) {
    nbt::VideoManager* video = reinterpret_cast<nbt::VideoManager*>(user_data);
    if (video) {
        video->postCodecConfig(config_data, config_len);
    }
}

static void onAudioFrame(uint8_t channel, const uint8_t* pcm, size_t pcm_len, uint64_t pts, void* user_data) {
    (void)user_data;
    if (g_audioBackend) g_audioBackend->onFrame(channel, pcm, pcm_len, pts);
}

static void onAudioConsumed(uint8_t channel, size_t bytes, void* user_data) {
    (void)user_data;
    g_session.postAudioConsumed(channel, bytes);
}

static void onAudioUnderflow(uint8_t channel, void* user_data) {
    (void)user_data;
    g_session.postAudioUnderflow(channel);
}

static void onAudioState(uint8_t channel, bool started, uint32_t rate, uint32_t channels, void* user_data) {
    (void)user_data;
    if (g_audioBackend) g_audioBackend->onStreamState(channel, started, rate, channels);
}

static double g_sessionStartS = 0;   // upSec() of the last onClientConnected
static int g_shortSessions = 0;      // sessions in a row that ended within kShortSessionS of connecting
static const double kShortSessionS = 15.0;
// Android Auto reports a call (phone status channel): the knob then sets the call volume. Session thread writes.
static volatile int g_phoneCall = nbt::kPhoneNoCall;   // nbt::PhoneCall
static void onPhoneCall(nbt::PhoneCall call, void*) {
    if (call != g_phoneCall)
        printf("[Phone] %s\n", call == nbt::kPhoneInCall ? "call active" : call == nbt::kPhoneRinging ? "call ringing" : "no call");
    g_phoneCall = call;
}

static void onSessionEnded(void* user_data) {
    nbt::UsbAccessory* usb = g_usb;
    const nbt::AASession::Outcome outcome = g_session.outcome();
    if (usb && g_owner.get() == nbt::kTransportUsb && outcome != nbt::AASession::kEstablished)
        usb->noteSessionFailed(outcome == nbt::AASession::kStale);
    g_sessionActive = false;
    g_owner.set(nbt::kTransportNone);
    nbt::TcpServer* server = reinterpret_cast<nbt::TcpServer*>(user_data);
    double now = upSec(), dur = g_sessionStartS > 0 ? now - g_sessionStartS : -1;
    printf("[Main] [%9.3f] Android Auto session ended after %.1f s. Resuming auto-connector probing...\n", now, dur);
    if (dur >= 0 && dur < kShortSessionS) ++g_shortSessions; else g_shortSessions = 0;
    if (g_shortSessions == 3 || (g_shortSessions > 3 && g_shortSessions % 10 == 0))
        printf("[Main] the phone ended %d sessions in a row within %.0f s of connecting (see the ByeByeRequest / "
               "'No data' lines above): Android Auto on the phone keeps giving up; its logcat (CAR.SERVICE) says why\n",
               g_shortSessions, kShortSessionS);
    if (server) {
        server->notifySessionEnded();
    }
    // Runs on the session thread (AASession::start() waits for it): drop stale frames and the
    // cached SPS/PPS. The overlay itself is handled by the main loop.
    if (g_video) g_video->endSession();
    // Browser: mixer stopped, source released. Bluetooth: queued audioconn requests dropped, NBT_BT_RELEASE.
    if (g_audioBackend) g_audioBackend->onSessionEnded();
    g_kombiNav.onSessionEnded();   // the worker clears a cluster/HUD arrow
    resetMedia("session ended");   // the iDrive app must not show the last track of a session that is over
    g_phoneCall = nbt::kPhoneNoCall;
}

// UsbAccessory: no new USB session (and no accessory switch) while a phone is already connected, and a USB bridge
// whose session is over (owner no longer USB) is ended.
static nbt::Transport sessionOwner(void*) {
    const nbt::Transport o = g_owner.get();
    // NBT_USB_OFFER: the driver accepted the popup and the Wi-Fi session was asked to end (ByeByeRequest) but is still
    // there, so USB may switch the phone anyway; startSession() then lets the USB session replace the Wi-Fi one. Wi-Fi
    // keeps going if the phone never comes over the cable. Normally the goodbye ends the session first and USB sees
    // a free car here.
    const bool granted = o == nbt::kTransportTcp && g_usbOffer.takeoverGranted() && g_offerByeDone;
    return granted ? nbt::kTransportNone : o;
}

// The one way a session starts, for both transports (the TCP accept / connector threads and the USB watch thread
// may call it at the same time): mayStart() decides whether `t` may take the session from its current owner.
static void startSession(int client_fd, nbt::TcpServer* server, nbt::Transport t) {
    pthread_mutex_lock(&g_connectMutex);
    nbt::Transport cur = g_owner.get();
    // "Android Auto over USB" closes the wireless path: the Bluetooth advert is off and this refuses the TCP
    // connection, so a phone that was paired for Wi-Fi cannot take the session instead of the cable.
    if (t == nbt::kTransportTcp && nbt::usbEnabled()) {
        printf("[Main] [%9.3f] refusing the wireless connection on fd %d: Android Auto over USB is selected "
               "(untick it to use Wi-Fi)\n", upSec(), client_fd);
        close(client_fd);
        pthread_mutex_unlock(&g_connectMutex);
        return;
    }
    // NBT_USB_OFFER: the driver chose USB, so a phone that comes back over Wi-Fi meanwhile (it lost its Wi-Fi session)
    // is turned away until the USB session has started.
    if (t == nbt::kTransportTcp && g_usbOffer.takeoverGranted()) {
        printf("[UsbOffer] [%9.3f] refusing the wireless connection on fd %d: switching this phone to USB\n", upSec(),
               client_fd);
        close(client_fd);
        pthread_mutex_unlock(&g_connectMutex);
        return;
    }
    const bool takeover = t == nbt::kTransportUsb && cur == nbt::kTransportTcp && g_usbOffer.takeoverGranted();
    if (!takeover && !nbt::mayStart(cur, t)) {
        printf("[Main] [%9.3f] %s Android Auto session running: refusing the %s connection on fd %d\n", upSec(),
               nbt::transportName(cur), nbt::transportName(t), client_fd);
        close(client_fd);
        pthread_mutex_unlock(&g_connectMutex);
        return;
    }
    if (takeover) printf("[UsbOffer] [%9.3f] the phone is on USB: ending the Wi-Fi session for it\n", upSec());
    if (t == nbt::kTransportUsb) g_usbOffer.takeoverDone();
    // End the session this one replaces (a wireless phone that reconnected before we noticed it left) before
    // starting: its onSessionEnded() runs now, so it cannot clear the new session's flags afterwards.
    g_session.stop();
    g_owner.set(t);
    g_sessionStartS = upSec();
    printf("[Main] [%9.3f] Android Auto client connected over %s on fd %d. Initializing aasdk session...\n",
           g_sessionStartS, nbt::transportName(t), client_fd);
    g_sessionActive = true;
    nbt::btResetRefusedRun();   // a working session ends any "car refused the phone" (coding) run
    g_noJoinAt = 0;
    g_noJoinRun = 0;
    resetMedia("new session");
    if (server) server->markSessionActive();
    if (g_video && nbt::VideoManager::cpHandoff()) g_video->prepareForSession();   // decoder ready before frames
    if (!g_session.start(client_fd)) {
        // start() closed the fd; make sure the server does not wait for a session that never began
        g_owner.set(nbt::kTransportNone);
        g_sessionActive = false;
        if (server) server->notifySessionEnded();
        pthread_mutex_unlock(&g_connectMutex);
        return;
    }
    if (g_audioBackend) g_audioBackend->onSessionStarted();   // Bluetooth mode: request the car's BT source
    pthread_mutex_unlock(&g_connectMutex);
}

static void onClientConnected(int client_fd, void* user_data) {
    startSession(client_fd, reinterpret_cast<nbt::TcpServer*>(user_data), nbt::kTransportTcp);
}

static void onUsbConnected(int client_fd, void* user_data) {
    startSession(client_fd, reinterpret_cast<nbt::TcpServer*>(user_data), nbt::kTransportUsb);
}

// One-shot diagnostics for "frames reach the decoder but nothing is visible": dump the LayerManager
// state and the QNX Screen window properties (order / above / below / visible) of our window and of
// the HMI's windows. Runs in its own thread so a slow cat can never stall the main loop.
static void* diagThread(void*) {
    char cmd[320];
    int me = (int)getpid();
    printf("[Diag] --- LayerManager ---\n");
    fflush(stdout);
    snprintf(cmd, sizeof(cmd), "/opt/sys/bin/LayerManagerControl get surface %d", nbt::VideoManager::aaSurface());
    system(cmd);                                                        // Android Auto's own surface (1282)
    if (!nbt::VideoManager::sharesCarPlaySurface())
        system("/opt/sys/bin/LayerManagerControl get surface 1280");   // the factory CarPlay's, read only
    system("/opt/sys/bin/LayerManagerControl get surface 256");
    system("/opt/sys/bin/LayerManagerControl get layer 0x80000000");
    system("/opt/sys/bin/LayerManagerControl get screen 0");
    printf("[Diag] --- Screen windows of this daemon (pid %d) ---\n", me);
    fflush(stdout);
    snprintf(cmd, sizeof(cmd), "ls -l /dev/screen/%d", me);
    system(cmd);
    snprintf(cmd, sizeof(cmd), "cat /dev/screen/%d/*/*", me);
    system(cmd);
    int hmi = 0;
    FILE* f = popen("pidin arg", "r");
    if (f) {
        char line[512];
        while (fgets(line, sizeof(line), f)) {
            if (strstr(line, "HmiMain3D")) { hmi = atoi(line); if (hmi > 0) break; }
        }
        pclose(f);
    }
    if (hmi > 0) {
        printf("[Diag] --- Screen windows of HmiMain3D (pid %d) ---\n", hmi);
        fflush(stdout);
        snprintf(cmd, sizeof(cmd), "ls -l /dev/screen/%d", hmi);
        system(cmd);
        snprintf(cmd, sizeof(cmd), "cat /dev/screen/%d/*/*", hmi);
        system(cmd);
    } else {
        printf("[Diag] HmiMain3D pid not found\n");
    }
    printf("[Diag] --- end ---\n");
    fflush(stdout);
    return NULL;
}

// ---- Volume OSD (NBT_VOL_OSD) ---------------------------------------------------------------------------
// The AA-side gain stage is the only volume we can actually set (no A2I/amp gain call exists on this unit), so
// the overlay and the gain belong together: every change goes through volumeApply().
static nbt::VolumeOsd  g_volumeOsd;
static nbt::BrowserAudio* g_browserAudio = NULL;

// The level the car reports on FBlock 0x20 is the amplifier's own master volume, which already governs our Android Auto
// output -- so by default the overlay only mirrors it. Re-applying the same curve on the AA mixer would attenuate twice.
// NBT_VOL_GAIN=1 also drives the AA mixer (full -40..0 dB curve) for the case where the car's volume turns out not to
// reach our stream; one flag, so that is decided on the car instead of guessed here.
static bool volGainEnabled() {
    static int v = -1;
    if (v < 0) { const char* e = getenv("NBT_VOL_GAIN"); v = (e && *e) ? atoi(e) : 0; }
    return v != 0;
}

static void volumeApply(int pct, bool setGain, nbt::PillLabel label) {
    const int p = nbt::volumeClampPct(pct);
    if (setGain && volGainEnabled() && g_browserAudio) g_browserAudio->setMediaGain(nbt::volumePctToGain(p));
    g_volumeOsd.setLevel(p, label);
    printf("[Volume] %d%% (%d dB) %s%s\n", p, nbt::volumePctToDb(p), nbt::pillLabelName(label),
           (setGain && volGainEnabled()) ? " [mixer]" : "");
}

// There is no demo sweep. The car's own volume arrives for real (AudioMaster 0x20/0x0C08, car-verified 2026-11-03) and
// drives the pill; a synthetic sweep only ever fought the driver's input. NBT_VOL_DEMO is gone and ignored.

// The pill reads the panel size from the projection window, so it is created once that window exists (lazily, here)
// and again only if the projection window is replaced.
static void* g_volOsdParent = NULL;
static bool g_volOsdOn = false;
// The volume pill is on by default (v1.9.13): NBT_VOL_OSD=0 turns it off. Since v1.9.18 it is LayerManager surface 1281
// of its own (car-verified 2026-11-05, tools/osd1281probe), no longer the Android Auto picture's surface 1280, which is
// what gave the black screen with only the pill, the reverse camera under Android Auto and the grey picture after the
// decoder rebuild (v1.9.08-v1.9.17).
static bool volOsdEnabled() {
    const char* v = getenv("NBT_VOL_OSD");
    if (!v || !*v) return true;
    return !(v[0] == '0' && (v[1] == 0 || v[1] == ' '));
}

static uint32_t monoMs();
// monoMs() of the last car control the driver touched (any controller key or turn, steering-wheel volume / voice, a car
// volume change), from g_carInput / onCarVolume. Overlay 4 tells the iDrive app "iDrive just reacted to the driver";
// overlay 1 when iDrive leaves the blank state means the car opened a screen of its own (camera, safety, warning).
static volatile uint32_t g_carInputMs = 0;
// A knob turn or push alone (overlay 5). iDrive does nothing with either on its blank Android Auto state, so the iDrive
// app no longer takes them for the driver opening a screen: the safety button pressed 1.4 s after a push left Android
// Auto over the safety menu (car 2026-11-05). Where iDrive's focus is elsewhere the app still counts them.
static volatile uint32_t g_knobInputMs = 0;
static bool knobOnlyInput(const char* what) { return what && (!strcmp(what, "ROTARY") || !strcmp(what, "PUSH")); }
static void onCarInput(const char* what, void*) {
    // Kept from iDrive: whatever iDrive shows next, this input did not open it.
    const int group = ownerGroup(what);
    uint32_t keptMask = 0;
    if (group >= 0 && keptKeys(&keptMask) && (keptMask & (1u << group))) return;
    if (knobOnlyInput(what)) g_knobInputMs = monoMs() | 1u;
    else g_carInputMs = monoMs() | 1u;
    static uint32_t s_logged = 0;
    if (monoMs() - s_logged > 2000u) { s_logged = monoMs(); printf("[Input] driver input: %s\n", what); }
}

// Car volume level (AudioMaster FBlock 0x20 fkt 0x0C08, car-verified 2026-11-03, car/volume_level.hpp): mirror it on
// the overlay. This is the value the amplifier actually applied, so the pill always matches what the driver hears.
// From g_carVolume on the DSI callback thread.
static void onCarVolume(const nbt::car::CarVolume& v, void*) {
    const int pct = nbt::car::VolumeLevel::percent(v.level, v.max);
    struct timespec ts;   // 64-bit ms, same base as SpeechOut (monoMs() wraps at 32 bit)
    clock_gettime(CLOCK_MONOTONIC, &ts);
    const uint64_t now = (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
    if (nbt::focusVolumeQuiet().quiet(now)) {   // level change caused by the nav prompt focus, not the driver
        printf("[Volume] %d%% (nav prompt focus, pill not shown)\n", pct);
        return;
    }
    g_carInputMs = monoMs() | 1u;   // iDrive draws its own volume bar: that is the driver, not the car
    volumeApply(pct, false, nbt::pillLabelFor(nbt::focusVolumeQuiet().routed(), g_phoneCall != nbt::kPhoneNoCall));
}

static uint32_t g_idrWaitMs = 0;   // decoder rebuilt on the way back: waiting for the phone's keyframe since
static unsigned g_idrAsks = 0;
// A dropped video frame: ask the phone for a keyframe (keyframe_ask.hpp). On unless NBT_DROP_IDR=0.
static nbt::KeyframeAsk g_keyframeAsk;   // main loop only
static bool dropIdrEnabled() {
    static int s = -1;
    if (s < 0) s = nbt::envFlag("NBT_DROP_IDR") != 0 ? 1 : 0;
    return s == 1;
}
// Take the pill's surface out of the Android Auto layer's order first, then remove its window: the order never names a
// surface whose window is gone.
static void volOsdDown(nbt::VideoManager& vm) {
    if (vm.overlaySurface()) {
        vm.setOverlaySurface(0);
        vm.applyOverlayOrder();
    }
    g_volumeOsd.stop();
    g_volOsdOn = false;
}
// Surface 1281 cannot take the picture's surface, so there is no ordering against mm-renderer's window and no rebuild
// with the decoder any more (v1.9.14-v1.9.17): one pill window per projection window, for the whole run.
static void ensureVolOsd(nbt::VideoManager& vm) {
    if (!volOsdEnabled() || !vm.hasWindow()) return;
    void* w = (void*)vm.screenWindow();
    if (w == g_volOsdParent) return;   // up, or already tried for this projection window
    if (g_volOsdOn) volOsdDown(vm);
    g_volOsdParent = w;
    printf("[VolOsd] projection window up: creating the volume pill (LayerManager surface %d)\n",
           nbt::VolumeOsd::kSurfaceId);
    g_volOsdOn = g_volumeOsd.start(vm.screenContext(), vm.screenWindow());
}
// The pill's surface joins the Android Auto layer's render order (on top of 1280) once LayerManager made it. Only
// VideoManager writes that order, and only from this thread, so a hide can never race a pill update.
static void syncVolOsdSurface(nbt::VideoManager& vm) {
    const int want = (g_volOsdOn && g_volumeOsd.surfaceReady() && !vm.overlayOrderFailed())
                         ? nbt::VolumeOsd::kSurfaceId : 0;
    if (want == vm.overlaySurface()) return;
    vm.setOverlaySurface(want);
    const bool now = vm.applyOverlayOrder();
    printf("[VolOsd] pill surface %d %s the Android Auto layer%s\n", nbt::VolumeOsd::kSurfaceId,
           want ? "added on top of 1280 in" : "taken out of", now ? "" : " (picture hidden: applied when it is shown)");
}

// ---- "Switch to USB?" popup (NBT_USB_OFFER=1) -----------------------------------------------------------------------
static nbt::UsbOfferOsd g_usbOfferOsd;
static void* g_usbOfferParent = NULL;   // main loop: the projection window the popup window was made for
static bool g_usbOfferOn = false;       // main loop: its window is up

static double offerTouchParam(const char* name, double def) {
    const char* e = getenv(name);
    return (e && *e) ? strtod(e, NULL) : def;
}

// A finger put down on the popup answers it; that finger never reaches the phone, up to its release.
static bool offerTouch(const nbt::TouchEventOut& ev) {
    static bool s_held = false;
    if (s_held) {
        if (ev.action == 1) s_held = false;   // the last finger up
        return true;
    }
    if (ev.action != 0 || ev.n <= 0 || !g_usbOffer.visible()) return false;
    int x, y, w, h;
    if (!g_usbOfferOsd.rect(x, y, w, h)) return false;
    // The touch forwarder's own panel -> canvas mapping (touch_probe.cpp), run backwards.
    static const double sx = offerTouchParam("NBT_TOUCH_SX", nbt::touchScale());
    static const double sy = offerTouchParam("NBT_TOUCH_SY", nbt::touchScale());
    static const double ox = offerTouchParam("NBT_TOUCH_OX", nbt::defaultTouchOffsetX(nbt::carConfig()));
    static const double oy = offerTouchParam("NBT_TOUCH_OY", 0.0);
    const int i = ev.index >= 0 && ev.index < ev.n ? ev.index : 0;
    if (!nbt::usbOfferTouchHit(ev.p[i].x, ev.p[i].y, sx, sy, ox, oy, x, y, w, h)) return false;
    if (!g_usbOffer.accept()) return false;
    printf("[UsbOffer] [%9.3f] tap on the popup: USB accepted\n", upSec());
    s_held = true;
    return true;
}

// Main loop, every tick. onScreen: the Android Auto picture is shown.
static void serviceUsbOffer(nbt::VideoManager& vm, bool onScreen) {
    if (!nbt::usbOfferEnabled()) return;
    // One popup window per projection window, like the volume pill (it reads the panel size from it).
    if (vm.hasWindow() && (void*)vm.screenWindow() != g_usbOfferParent) {
        if (g_usbOfferOn) {   // out of the render order before its window goes
            vm.setOfferSurface(0);
            vm.applyOverlayOrder();
            g_usbOfferOsd.stop();
        }
        g_usbOfferParent = (void*)vm.screenWindow();
        g_usbOfferOn = g_usbOfferOsd.start(g_usbOfferParent);
    }
    const int surface = (g_usbOfferOn && g_usbOfferOsd.surfaceReady()) ? nbt::UsbOfferOsd::kSurfaceId : 0;
    if (surface != vm.offerSurface()) {
        vm.setOfferSurface(surface);
        const bool now = vm.applyOverlayOrder();
        printf("[UsbOffer] popup surface %d %s the Android Auto layer%s\n", nbt::UsbOfferOsd::kSurfaceId,
               surface ? "added under the volume pill in" : "taken out of",
               now ? "" : " (picture hidden: applied when it is shown)");
    }
    nbt::UsbAccessory* usb = g_usb;
    const bool wifi = g_sessionActive && g_owner.get() == nbt::kTransportTcp;
    g_usbOfferOsd.setSecondsLeft(
        g_usbOffer.step(monoMs(), wifi, usb && usb->phoneWaiting(), onScreen && vm.offerSurface() > 0));

    // Accepted: end the Wi-Fi session with a goodbye first, so the phone knows it ended on purpose and does not try to
    // get back on Wi-Fi while it is asked to start over USB (car 2026-12-01: cut without one, the phone stayed silent on
    // USB and kept reopening Bluetooth). Once it is gone the USB watcher sees a free car and switches the phone as for
    // any plug-in. No answer within kByeMs: the session is replaced by the USB one as before (g_offerByeDone).
    static const uint32_t kByeMs = 1000;
    if (g_usbOffer.granted() && !g_offerByeDone) {
        if (g_sessionActive && g_owner.get() == nbt::kTransportTcp) {
            printf("[UsbOffer] [%9.3f] ending the Wi-Fi session with a ByeByeRequest before the phone goes to USB\n",
                   upSec());
            const double t0 = upSec();
            // Reason DEVICE_SWITCH, not QUIT: after QUIT the A53 left the car's Bluetooth during the USB session and
            // never came back on Wi-Fi after the unplug (car 2026-12-01, 16:17). Main loop waits: the popup is gone.
            const bool ended = g_session.byeAndWait(kByeMs, nbt::AA_BYE_REASON_DEVICE_SWITCH);
            if (ended)
                printf("[UsbOffer] [%9.3f] the phone ended the Wi-Fi session after %.0f ms: USB takes it from here\n",
                       upSec(), (upSec() - t0) * 1000.0);
            else
                printf("[UsbOffer] [%9.3f] no answer to the ByeByeRequest in %u ms: the USB session will replace the "
                       "Wi-Fi one\n", upSec(), (unsigned)kByeMs);
        }
        g_offerByeDone = true;
    } else if (!g_usbOffer.granted()) {
        g_offerByeDone = false;
    }
}

static void onTouchEvent(const nbt::TouchEventOut& ev, void* user) {
    if (!g_inputToPhone) return;   // iDrive owns the screen (driver exited AA or reverse camera)
    if (offerTouch(ev)) return;    // NBT_USB_OFFER: a tap on the "switch to USB?" popup
    static_cast<nbt::AASession*>(user)->postTouchEvent(ev);
}

// Session thread: the phone answered its own VideoFocusRequest (Toyota/"exit" icon = native, or back to projection).
static void onVideoFocusRequest(bool projected, uint32_t reason, void* user) {
    (void)user;
    printf("[Focus] phone requests %s (reason %u)\n", projected ? "PROJECTION" : "NATIVE UI (exit to iDrive)", reason);
    pushSlot(g_focusQ, &g_focusN, projected ? 1 : 2);
}

// iDrive knob / tilt / hard keys (default on, NBT_KNOB=0 disables) -> phone (MOST DSI connection thread).
// ---- BACK held -> minimize Android Auto ---------------------------------------------------------------------
// Holding the iDrive BACK key for NBT_BACK_HOLD_MS (default 2500, 0 = off: BACK goes straight to the phone) gives
// iDrive the screen, like the phone's exit-to-car icon; the iDrive Android Auto entry brings it back. To tell a hold
// from a press, BACK is not forwarded on key-down: a release before the hold time sends down+up to the phone (Android
// acts on BACK at key-up anyway); a completed hold is swallowed.
static volatile uint32_t g_backDownMs = 0;
static volatile sig_atomic_t g_backState = 0;   // 0 idle, 1 held (not yet sent), 2 hold fired
static uint32_t monoMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000);
}
// ---- now playing (audio/media_state.hpp) -----------------------------------------------------------------------
// The phone's media playback channel (12) carries 0x8001 status about once a second and 0x8003 metadata per track. The
// merge lives in media_state.hpp; here it is published for the iDrive app as /dev/shmem/nbt-aad-media (a line record,
// written in place like the menu-entry state) and served on the control port:
//   "media"               -> the record, as a UDP reply (the app polls this while its Now Playing page is up)
//   "media next" / "prev" / "playpause" / "play" / "pause" -> the Android media key to the phone (input channel 7)
// The keys also come from the steering wheel (car/mfl.hpp, NBT_MFL_*). Both are only forwarded when the audio mode is not
// Bluetooth, where the phone already plays over A2DP and the car's own AVRCP handling owns those keys.
static const char* const kMediaFile = "/dev/shmem/nbt-aad-media";
static nbt::MediaState g_media;
static pthread_mutex_t g_mediaMutex = PTHREAD_MUTEX_INITIALIZER;
static bool g_mediaKeysToPhone = false;   // set at start-up from the audio mode
static bool g_wheelMediaKeys = false;     // "Native Functionality Media Controls Restore" (nbt_env.hpp lciMediaKeysEnabled())
static uint32_t g_mediaWriteMs = 0;       // monoMs() of the last record write

// Caller holds g_mediaMutex. One fixed record written over the old bytes before the file is shortened (QNX /dev/shmem
// has no rename, and the app must never read a half-written line).
static void writeMediaRecordLocked() {
    const std::string rec = nbt::mediaRecord(g_media);
    int fd = open(kMediaFile, O_WRONLY | O_CREAT, 0666);
    static bool s_warned = false;
    if (fd < 0) {
        if (!s_warned) { printf("[Media] cannot write %s: %s\n", kMediaFile, strerror(errno)); s_warned = true; }
        return;
    }
    fchmod(fd, 0666);
    ssize_t w = write(fd, rec.data(), rec.size());
    if (w == (ssize_t)rec.size()) ftruncate(fd, (off_t)rec.size());
    else if (!s_warned) { printf("[Media] short write to %s\n", kMediaFile); s_warned = true; }
    close(fd);
}

static void resetMedia(const char* why) {
    pthread_mutex_lock(&g_mediaMutex);
    g_media.clear();
    writeMediaRecordLocked();
    pthread_mutex_unlock(&g_mediaMutex);
    g_kombiNav.setNowPlaying(std::string());
    g_kombiMedia.update(std::string(), false);
    g_kombiList.update(std::string(), std::string(), std::string(), std::string(), false);
    printf("[Media] cleared (%s)\n", why);
}

// Session thread, never blocks: merge, log a change, rewrite the record (at most 5 times a second).
static void onMediaStatus(uint16_t msg_id, const uint8_t* body, size_t len, void* user_data) {
    (void)user_data;
    pthread_mutex_lock(&g_mediaMutex);
    const bool changed = nbt::mediaMerge(g_media, msg_id, body, len);
    const uint32_t now = monoMs();
    g_media.updatedMs = now;
    g_kombiMedia.update(nbt::mediaClean(g_media.song), g_media.state == 2);   // 2 = playing
    if (changed) {
        printf("[Media] %s\n", nbt::mediaLine(g_media).c_str());
        if (g_mediaWriteMs == 0 || (uint32_t)(now - g_mediaWriteMs) >= 200) {
            g_mediaWriteMs = now;
            writeMediaRecordLocked();
        }
    }
    const std::string line = changed ? nbt::mediaClusterLine(g_media) : std::string();
    // The cluster's own list instance (NBT_KOMBI_LIST): title / artist / album as three rows, the app name as its
    // header. update() only takes a mutex - the worker rate-limits and does the network.
    const std::string listSong = g_media.song, listArtist = g_media.artist, listAlbum = g_media.album,
                      listSource = g_media.source;
    const bool listPlaying = g_media.state == 2;                  // 2 = playing
    const unsigned cardState = g_media.state, cardPos = g_media.position, cardDur = g_media.duration;
    pthread_mutex_unlock(&g_mediaMutex);
    if (changed) g_kombiNav.setNowPlaying(line);       // the cluster's idle text, when that setting is on
    g_kombiList.update(listSong, listArtist, listAlbum, listSource, listPlaying);
#ifdef NBT_CLUSTER_VIDEO
    // The cluster media card (cluster/video/media_card.hpp): the track, and the album art bytes as the phone sent them.
    idriver_cluster_card_media(listSong.c_str(), listArtist.c_str(), listAlbum.c_str(), cardState, cardPos, cardDur);
    if (msg_id == 0x8003 && body) {
        nbt::proto::PbReader r(body, len);
        nbt::proto::PbField f;
        bool art = false;
        while (r.next(f)) {
            if (f.num == 4 && f.wire == nbt::proto::WIRE_LENGTH) { idriver_cluster_card_art(f.data, f.len); art = true; }
        }
        if (!art) idriver_cluster_card_art(NULL, 0);
    }
#endif
}

// One press: a media key acts on the down edge, and the phone expects the release too.
static void sendMediaKey(uint32_t key, const char* what) {
    if (!g_mediaKeysToPhone) { printf("[Media] %s ignored: audio mode is Bluetooth\n", what); return; }
    if (!g_sessionActive) { printf("[Media] %s ignored: no Android Auto session\n", what); return; }
    printf("[Media] %s -> AA key %u\n", what, key);
    g_session.postKeyEvent(key, true);
    g_session.postKeyEvent(key, false);
}

// A selection the KOMBI reports back on our own list instance (0x2C; no J29 capture has one, so this may never run):
// the row means the same thing a thumb-wheel press on it means. Only Previous and Next are selectable - the title row
// is display-only, so it has no action. Client worker thread.
static void onKombiListSelect(int action, void*) {
    if (action == (int)nbt::ricown::KombiListClient::kPressPrevious)
        sendMediaKey(nbt::AAK_MEDIA_PREVIOUS, "cluster list selection: Previous");
    else if (action == (int)nbt::ricown::KombiListClient::kPressNext)
        sendMediaKey(nbt::AAK_MEDIA_NEXT, "cluster list selection: Next");
}

// The gesture camera's two-finger gesture (capture thread, once per gesture; native audio only). iDrive got the same
// gesture and skips its own active source, which in native audio is the browser source with nothing behind it.
static void onCameraGesture(int id, void*) {
    if (id != 5) return;
    if (!nbt::gestureSkipEnabled()) {
        printf("[Gesture] two fingers: nothing sent (\"Switch 2 Finger Gesture to Mute\" is on: iDrive mutes)\n");
        return;
    }
    sendMediaKey(nbt::AAK_MEDIA_NEXT, "two-finger gesture");
}

static bool mediaCtlPrepare(const char* cmd, std::string& reply) {
    while (*cmd == ' ' || *cmd == '\n' || *cmd == '\r') ++cmd;
    char word[16];
    size_t n = 0;
    while (cmd[n] && cmd[n] != ' ' && cmd[n] != '\n' && cmd[n] != '\r' && n + 1 < sizeof(word)) { word[n] = cmd[n]; ++n; }
    word[n] = 0;
    if (!word[0]) {                                   // bare "media": the record as it stands (the app's poll)
        pthread_mutex_lock(&g_mediaMutex);
        reply = nbt::mediaRecord(g_media);
        pthread_mutex_unlock(&g_mediaMutex);
        return true;
    }
    if (!strcmp(word, "next")) sendMediaKey(nbt::AAK_MEDIA_NEXT, "next");
    else if (!strcmp(word, "prev")) sendMediaKey(nbt::AAK_MEDIA_PREVIOUS, "prev");
    else if (!strcmp(word, "playpause")) sendMediaKey(nbt::AAK_MEDIA_PLAY_PAUSE, "play/pause");
    else if (!strcmp(word, "play")) sendMediaKey(nbt::AAK_MEDIA_PLAY, "play");
    else if (!strcmp(word, "pause")) sendMediaKey(nbt::AAK_MEDIA_PAUSE, "pause");
    else printf("[Media] unknown command '%s'\n", word);
    return false;
}

// Shell test path: `echo next > /dev/shmem/nbt-aad-media.cmd` (the daemon removes the file). Same words as the control
// port, so the media keys can be tried from the unit's shell without the iDrive app or a mapped steering wheel.
static void* mediaMailThread(void*) {
    const char* path = "/dev/shmem/nbt-aad-media.cmd";
    while (g_running) {
        if (access(path, F_OK) == 0) {
            char cmd[64] = "";
            FILE* f = fopen(path, "r");
            if (f) { if (!fgets(cmd, sizeof(cmd), f)) cmd[0] = 0; fclose(f); }
            unlink(path);
            printf("[Media] command from %s: '%s'\n", path, cmd);
            std::string reply;
            mediaCtlPrepare(cmd, reply);
        }
        usleep(250000);
    }
    return NULL;
}

static uint32_t backHoldMs() {
    static int v = -1;
    if (v < 0) {
        const char* e = getenv("NBT_BACK_HOLD_MS");
        v = (e && *e) ? atoi(e) : 2500;
        if (v < 0) v = 0;
    }
    return (uint32_t)v;
}

// ---- MENU key while Android Auto is on screen ------------------------------------------------------------------
// iDrive always sees MENU too (the knob events are copies) and leaves our blank state for its main menu.
// Default: MENU belongs to Android Auto (its home / app launcher); the daemon reports the press in the state file
// (overlay 3 for 3 s) and the iDrive app puts iDrive straight back on the blank state instead of treating it as a hard
// key. "MENU key opens iDrive" (iDrive menu checkbox, flag file below): MENU is not sent to the phone and Android Auto
// minimizes at once, like MENU leaving native CarPlay.
static const char* const kMenuIdriveFlag   = "menu-idrive";   // nbt_paths.hpp flagSet()
static volatile uint32_t g_keyToPhoneMs = 0;   // monoMs() of the last MENU / COM / MEDIA / NAV / MAP press sent to the phone
static bool menuOpensIdrive() { return nbt::flagSet(kMenuIdriveFlag); }

// The car's GPS fix (DSI callback thread, about 1 Hz) -> AA LOCATION sensor. Kept between sessions, age-checked at sending.
static void onCarLocation(const nbt::LocationFix& fix, void* user) {
    static_cast<nbt::AASession*>(user)->postCarLocation(fix);
}

// The car's satellite count (DSI callback thread) -> AA GPS_SATELLITE sensor. The session sends it on its own timer.
static void onCarSatellites(const nbt::SatelliteStatus& status, void* user) {
    static_cast<nbt::AASession*>(user)->postCarSatellites(status);
}

// Radio change (DSI callback, app control thread, main at start): only queues the update for the session thread.
static void onRadioChange(void* user) { static_cast<nbt::AASession*>(user)->postRadioUpdate(); }

// The car's heading (DSI callback thread, about 1 Hz) -> AA COMPASS sensor. Kept between sessions.
static void onCarCompass(int32_t bearing_e6, void* user) {
    static_cast<nbt::AASession*>(user)->postCarCompass(bearing_e6);
}

// The car's wheel speed (DSI callback thread, about 2 Hz while moving) -> AA CAR_SPEED sensor.
static void onCarSpeed(const nbt::CarSpeedSample& speed, void* user) {
    static_cast<nbt::AASession*>(user)->postCarSpeed(speed);
}

// The car's gear when it changes (DSI callback thread, or the control thread from the iDrive app) -> AA GEAR sensor.
static void onCarGear(int aaGear, void* user) {
    static_cast<nbt::AASession*>(user)->postCarGear(aaGear);
}

// The car's parking brake when it changes (DSI callback thread) -> AA PARKING_BRAKE sensor.
static void onCarParkingBrake(bool on, void* user) {
    static_cast<nbt::AASession*>(user)->postCarParkingBrake(on);
}

static void onKnobEvent(const nbt::car::CcsEvent& ev, void* user) {
    nbt::AASession* s = static_cast<nbt::AASession*>(user);
    // While the iDrive app's hook keeps Android Auto's inputs from iDrive, the owner decides, not the screen. iDrive never
    // saw a kept one, so there is no iDrive screen to undo afterwards (no overlay 3 / 5). A release goes where its press
    // went. MENU that opens iDrive is left to the code further down: it minimizes Android Auto.
    enum { kOld = 0, kOurs, kCars };
    int route = kOld;
    const int group = ownerGroup(ev.what);
    if (group >= 0 && !(group == nbt::keyown::kMenu && menuOpensIdrive())) {
        static int s_route[nbt::keyown::kGroups];        // MOST client thread only
        // A tilt that goes on to another direction without being let go stays where it began, as in the hook.
        if (ev.kind == 2 || (ev.down && !ev.rolled)) {
            uint32_t keptMask = 0;
            s_route[group] = !keptKeys(&keptMask) ? kOld : (keptMask & (1u << group)) ? kOurs : kCars;
            if (ev.kind == 1 && s_route[group] == kCars) printf("[Knob] %s: iDrive's key now\n", ev.what);
        }
        route = s_route[group];
        if (route == kCars) return;
        if (route == kOurs && group >= nbt::keyown::kOption && group < nbt::keyown::kSlots) {
            // COM / MEDIA / NAV / MAP (and OPTION with a function): Android Auto's from any screen, and they bring it to the
            // front.
            if (ev.down) {
                printf("[Knob] %s: Android Auto's key%s\n", ev.what,
                       !g_inputToPhone ? ", bringing Android Auto to the front" : "");
                if (!g_inputToPhone) { g_showReq = 1; g_mainWake = 1; }
            }
            static nbt::keyown::CallKey s_callKey;       // MOST client thread only
            const uint32_t key = s_callKey.toSend(group, ev.keycode, ev.down != 0,
                                                  g_phoneCall == nbt::kPhoneInCall);
            if (ev.down && key != ev.keycode) printf("[Knob] %s: in a call, so the phone page key (%u)\n", ev.what, (unsigned)key);
            s->postKeyEvent(key, ev.down != 0);
            return;
        }
    }
    const bool kept = route == kOurs;
    const bool back_hold = (ev.kind == 1 && ev.keycode == nbt::AAK_BACK && backHoldMs() > 0);
    if (back_hold && !ev.down) {
        int st = g_backState;
        g_backState = 0;
        if (st == 0) return;   // the press went to iDrive (it owned the screen): no hold timer ran, nothing to report
        if (ev.cancel) {       // the MOST link went away with BACK held: not a short press, so the phone gets nothing
            printf("[Knob] BACK hold cancelled: MOST link lost\n");
            return;
        }
        printf("[Knob] BACK released after %u ms (%s)\n", (unsigned)(monoMs() - g_backDownMs),
               st == 2 ? "hold already fired" : g_inputToPhone ? "short press -> phone" : "short press, iDrive owns the screen");
        if (st == 1 && g_inputToPhone) {        // short press: deliver it now
            if (!kept) g_keyToPhoneMs = monoMs() | 1u;   // iDrive popped back a state too: the iDrive app re-holds
            s->postKeyEvent(ev.keycode, true);
            s->postKeyEvent(ev.keycode, false);
        }
        return;                                   // st == 2: the hold already minimized AA, swallow the release
    }
    if (ev.what && !strcmp(ev.what, "MFL_ROTARY")) {   // thumb-wheel turn (fkt C30, rest 7f)
        g_wheelTurns.turn((uint8_t)(ev.delta + 0x7F), monoMs());
        if (g_kombiList.handlesWheel()) {
            // One step per excursion away from 7f: a single notch arrives as 7f -> 83 -> 80 -> 7f (or 7c -> 7d), so only
            // the frame that LEAVES 7f counts; the way back is the same notch, not a second one.
            static int s_lastDelta = 0;
            const int prev = s_lastDelta;
            s_lastDelta = ev.delta;
            if (ev.delta != 0 && prev == 0) g_kombiList.wheelTurn(ev.delta);
        }
        return;
    }
    if (ev.what && !strcmp(ev.what, "MFL_WHEEL")) {   // thumb-wheel press (fkt C31, 01 down / 00 up)
        if (!ev.down) { g_wheelTurns.touch(monoMs()); return; }
        if (g_kombiList.handlesWheel()) {             // our own list instance is up: its cursor row decides
            const nbt::ricown::KombiListClient::WheelAction a = g_kombiList.wheelPress();
            if (a == nbt::ricown::KombiListClient::kPressPrevious)
                sendMediaKey(nbt::AAK_MEDIA_PREVIOUS, "cluster list: Previous");
            else if (a == nbt::ricown::KombiListClient::kPressNext)
                sendMediaKey(nbt::AAK_MEDIA_NEXT, "cluster list: Next");
            return;
        }
        if (!g_wheelMediaKeys) {
            printf("[Media] thumb-wheel press ignored: Native Functionality Media Controls Restore is off\n");
            return;
        }
        std::string why;
        int a = g_kombiMedia.wheelPress(&why, ev.delta);
        if (a == nbt::riclist::kPressNone && !g_useProfileWheelPolicy && !g_kombiMedia.kombiSeen()) {
            // No packet to an Ethernet KOMBI ever seen (BMW F-series: the cluster is on MOST): the wheel's last notch.
            const char* w = "";
            a = g_wheelTurns.press(monoMs(), &w);
            printf("[KombiMedia] thumb-wheel press: no cluster list on the network (MOST cluster), row from the wheel's "
                   "last turn: %s\n", a == nbt::riclist::kPressNext ? "Next title" : a == nbt::riclist::kPressPrev
                                                                      ? "Previous title" : w);
            if (a == nbt::riclist::kPressNone) why = w;
        }
        if (a == nbt::riclist::kPressNext) sendMediaKey(nbt::AAK_MEDIA_NEXT, "thumb-wheel press on Next title");
        else if (a == nbt::riclist::kPressPrev) sendMediaKey(nbt::AAK_MEDIA_PREVIOUS, "thumb-wheel press on Previous title");
        else printf("[KombiMedia] thumb-wheel press: nothing sent (%s)\n", why.c_str());
        return;   // never reaches the phone as a key of its own
    }
    if (ev.what && (!strcmp(ev.what, "MFL_NEXT") || !strcmp(ev.what, "MFL_PREV") ||
                    !strcmp(ev.what, "MFL_PLAYPAUSE"))) {   // steering-wheel media keys (car/mfl.hpp)
        if (!g_wheelMediaKeys) {
            if (ev.down) printf("[Media] %s ignored: Native Functionality Media Controls Restore is off\n", ev.what);
            return;
        }
        if (ev.down) {
            if (ev.keycode == nbt::AAK_MEDIA_NEXT || ev.keycode == nbt::AAK_MEDIA_PREVIOUS)
                g_kombiMedia.directTrackKeySeen();
            sendMediaKey(ev.keycode, ev.what);
        }
        return;   // iDrive's copy of the key is its own business: nothing here acts on it in a non-Bluetooth mode
    }
    if (ev.what && !strcmp(ev.what, "PTT")) {     // steering-wheel voice button long press (NBT_PTT_ASSISTANT), any screen
        printf("[PTT] Assistant key %s -> phone\n", ev.down ? "down" : "up");
        s->postKeyEvent(ev.keycode, ev.down != 0);
        return;
    }
    // Knob drives iDrive while it owns the screen. The phone still gets the release of a press that was its own.
    if (!g_inputToPhone && !(kept && ev.kind == 1 && !ev.down)) return;
    // NBT_USB_OFFER: a knob push while the "switch to USB?" popup is up answers it; that push (down, repeats and up)
    // never reaches the phone.
    if (ev.kind == 1 && ev.keycode == nbt::AAK_DPAD_CENTER) {
        static bool s_offerPush = false;
        if (s_offerPush) {
            if (!ev.down) s_offerPush = false;
            return;
        }
        if (ev.down && g_usbOffer.accept()) {
            printf("[UsbOffer] [%9.3f] knob push on the popup: USB accepted\n", upSec());
            s_offerPush = true;
            return;
        }
    }
    if (ev.kind == 1 && ev.keycode == nbt::AAK_HOME) {
        if (menuOpensIdrive()) {
            if (ev.down) {
                printf("[Knob] MENU: iDrive menu (menu-idrive on): minimizing Android Auto\n");
                // iDrive is already on its main menu: tell the iDrive app (overlay 0) on this tick, not the next one,
                // or its status poll puts iDrive back on the blank state for a second. An earlier key's overlay 3
                // must not outlive this MENU either.
                g_keyToPhoneMs = 0;
                g_hideReq = 1;
                g_mainWake = 1;
                publishKeyOwner();                // the knob is iDrive's from here on
            }
            return;                               // never reaches the phone in this mode
        }
        if (ev.down && !kept) {
            g_keyToPhoneMs = monoMs() | 1u;        // | 1: never 0
            printf("[Knob] MENU: Android Auto's menu (iDrive app puts iDrive back on the blank state)\n");
        }
    }
    // COM / MEDIA / NAV / MAP go to the phone too (Android Auto's dialer / media / maps), and iDrive also acts on its copy
    // and leaves our blank state. Report them like MENU (overlay 3), so the iDrive app puts iDrive back instead of taking
    // it for a hard key that leaves Android Auto (car 2026-10-29: presses within 3 s of a MENU press stayed, the others minimized).
    // NBT_KEY_COM / _MEDIA / _NAV / _MAP=0 keeps a key for iDrive only (then it leaves Android Auto as before).
    if (ev.kind == 1 && ev.down && ev.what &&
        (!strcmp(ev.what, "COM") || !strcmp(ev.what, "MEDIA") || !strcmp(ev.what, "NAV") || !strcmp(ev.what, "MAP"))) {
        g_keyToPhoneMs = monoMs() | 1u;
        printf("[Knob] %s: Android Auto (iDrive app puts iDrive back on the blank state)\n", ev.what);
    }
    if (back_hold && ev.down) {
        if (g_backState == 0) {                   // ignore auto-repeat downs: they must not restart the timer
            g_backDownMs = monoMs();
            g_backState = 1;
            printf("[Knob] BACK down: hold timer started (%u ms)\n", backHoldMs());
        }
        return;
    }
    if (ev.kind == 2) {
        if (!kept) g_knobInputMs = monoMs() | 1u; // a turn: overlay 5, iDrive does nothing with it on the blank state
        s->postRelativeEvent(ev.keycode, ev.delta);
    } else {
        // Every key that reaches the phone: iDrive got the same key and may have left the blank state (BACK pops its
        // history, which after a MENU / hard-key re-hold is the iDrive main menu, not our menu: car 2026-10-29 short
        // BACK minimized Android Auto). Overlay 3 makes the iDrive app put it back instead of minimizing. Not the
        // knob's push: on the blank state iDrive does nothing with it (overlay 5, g_knobInputMs).
        if (ev.down && !kept) {
            if (ev.keycode == nbt::AAK_DPAD_CENTER) g_knobInputMs = monoMs() | 1u;
            else g_keyToPhoneMs = monoMs() | 1u;
        }
        s->postKeyEvent(ev.keycode, ev.down != 0);
    }
}

#define NBT_AAD_BUILD "v1.9.134"

// Marker the RHMI app scans for (scanFileFor) to show the daemon version without spawning it:
// keep the prefix exact.
extern "C" __attribute__((used)) const char kNbtAadVersionTag[] = "NBT-AAD-VERSION=" NBT_AAD_BUILD;
// ---- log (async_log.hpp) ----------------------------------------------------------------------------------------
// printf & co. go into a queue (log_wrap.cpp); a writer thread appends them to the RAM log /dev/shmem/nbt-aad.log
// (kept across restarts; 5 MB, then nbt-aad.old.log: at most two files) and a copier thread appends the lines added since its
// last copy to the USB stick ("Save logs to USB" checkbox, usb_log.hpp) or to NBT_LOG_FILE every 2 s, fsync every 2 s. No
// worker thread waits on the stick or the RAM disk; a full queue drops lines and says so. Started by the iDrive app or the plugin (stdout /dev/null,
// the plugin's nbt-aad-stdout.log, or the RAM log itself from an older plugin), fds 1 and 2 become the RAM log; from
// a shell the terminal / the user's redirect also gets every line.
static bool g_noLog = false;   // "Disable logging (performance test)": every sink off, stdout to /dev/null

static void stdoutToNull() {
    fflush(stdout);
    if (!freopen("/dev/null", "a", stdout)) return;
    setvbuf(stdout, NULL, _IOLBF, 0);
    dup2(fileno(stdout), 2);
}

static bool fdIsFile(int fd, const char* path) {
    struct stat a, b;
    if (fstat(fd, &a) != 0 || stat(path, &b) != 0) return false;
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}

static bool usbLogOn() { return !g_noLog && nbt::usblog::enabled(); }

// Logged when the USB log closes because the setting read as off: an untick removes the flag file from a data dir that
// is still there; a data dir that no longer answers points to the head unit shutting down. (Several USB logs end with
// the setting reading off mid-drive and no shutdown lines.)
static void usbOffDetail(char* out, size_t n) {
    const nbt::FilePath flag = nbt::dataFile(nbt::usblog::kFlagName);
    const int fe = access(flag.c_str(), F_OK) == 0 ? 0 : errno;
    struct stat st;
    const int de = stat(nbt::dataDir(), &st) == 0 ? 0 : errno;
    if (de) snprintf(out, n, "data dir %s not reachable: %s - head unit shutting down?", nbt::dataDir(), strerror(de));
    else snprintf(out, n, "%s: %s, data dir still there - unticked", flag.c_str(), fe ? strerror(fe) : "present again");
}

static void startLog() {
    if (g_noLog) return;
    nbt::alog::Config c;
    c.ram_path = nbt::ramlog::kDaemonPath;
    c.ram_max = nbt::ramlog::kMaxBytes;
    c.ram_enabled = nbt::envFlag("NBT_RAM_LOG") != 0;   // unset stays on
    const char* lf = getenv("NBT_LOG_FILE");
    if (lf && *lf) c.forced_path = lf;
    c.usb_enabled = &usbLogOn;
    c.usb_off_detail = &usbOffDetail;
    c.usb_keep = nbt::usblog::keepCount(getenv("NBT_USB_LOG_KEEP"));
    const bool stdoutFile = fdIsFile(1, nbt::ramlog::kDaemonStdoutPath);
    if (stdoutFile || fdIsFile(1, "/dev/null") || fdIsFile(1, nbt::ramlog::kDaemonPath)) {
        if (stdoutFile) printf("[Log] start-up output ends here; the log continues in %s\n", nbt::ramlog::kDaemonPath);
        c.dup_stdio = true;
    } else {
        c.console_fd = dup(1);
    }
    fflush(stdout);
    if (!nbt::alog::start(c)) {
        printf("[Log] cannot open the RAM log %s (%s): logging to stdout as before\n", c.ram_path, strerror(errno));
        return;
    }
    nbt::g_crash_log = &nbt::alog::crashDrain;
}

static void printHuVersion() {
    char v[96];
    nbt::huVersion(v, sizeof(v));
    printf("  HU software / nav version: %s\n", v);
}

// ---- PF rules by default --------------------------------------------------------------------------------------------
// The car's packet filter blocks Android Auto's TCP 5277. Before, nbt-aad switched the whole filter off at every start
// ('pfctl -d') unless the driver had pressed Install PF Rules (pf_aa: four pass rules in /etc/pf.conf, NBT_KEEP_PF=1),
// and with the filter off the car's own connected services can break (#329). Now the rules are installed once,
// automatically, at the first start without NBT_KEEP_PF=1; the iDrive rows (Install / Check / Uninstall PF Rules)
// still work as before. Not done when: NBT_PF_AUTO=0, the driver pressed Uninstall PF Rules (pf-auto.off), or an
// automatic install failed before (pf-auto.failed: until Install PF Rules is pressed). A failed install falls back to
// the old 'pfctl -d'.
static const char* const kPfAutoOffName = "pf-auto.off";
static const char* const kPfAutoFailedName = "pf-auto.failed";

static void touchMarker(const char* path) {
    FILE* f = fopen(path, "w");
    if (f) fclose(f);
}

static bool fileExists(const char* path) {
    struct stat st;
    return stat(path, &st) == 0;
}

// true: the rules are in place (installed now or already) and nbt-aad must leave the filter on.
static bool pfAutoInstall() {
    if (nbt::envFlag("NBT_PF_AUTO") == 0) {
        printf("[Main] PF rules: automatic install off (NBT_PF_AUTO=0)\n");
        return false;
    }
    const std::string off = nbt::confFile(kPfAutoOffName).c_str(), failed = nbt::confFile(kPfAutoFailedName).c_str();
    if (fileExists(off.c_str())) {
        printf("[Main] PF rules: not installed automatically (Uninstall PF Rules was pressed; %s)\n", off.c_str());
        return false;
    }
    if (fileExists(failed.c_str())) {
        printf("[Main] PF rules: an automatic install failed before (%s): press Install PF Rules in Settings to try "
               "again\n", failed.c_str());
        return false;
    }
    printf("[Main] PF rules: installing the Android Auto rules into the car's packet filter (once; NBT_PF_AUTO=0 turns "
           "this off)\n");
    fflush(stdout);
    static char envPath[160], bakPath[160];
    snprintf(envPath, sizeof(envPath), "%s", nbt::confFile(nbt::kDaemonEnvName).c_str());
    snprintf(bakPath, sizeof(bakPath), "%s", nbt::confFile(nbt::kPfBackupName).c_str());
    if (nbt::packaged()) nbt::makeDataDir();
    static char a0[] = "nbt-aad", mode[] = "--install", load[] = "--load", optEnv[] = "--env", optBak[] = "--backup";
    char* pfArgv[] = { a0, mode, optEnv, envPath, optBak, bakPath, load, NULL };
    const int rc = nbt::pfaa::run(7, pfArgv);
    if (rc == 0) {
        setenv("NBT_KEEP_PF", "1", 1);   // this run, too (pf_aa wrote it into nbt-aad.env for the next ones)
        printf("[Main] PF rules: installed and active; the packet filter stays on\n");
        return true;
    }
    touchMarker(failed.c_str());
    printf("[Main] PF rules: automatic install failed (pf_aa exit %d): switching the packet filter off as before; "
           "Install PF Rules in Settings tries again\n", rc);
    return false;
}

extern char** environ;

// [Settings] lines right under the banner: what this run was configured with, so a log attached to an issue says it by
// itself (settings_report.hpp). The NBT_ variables (nbt-aad.env, plus anything the starter set; passwords masked, VIN
// shortened), then every file in the settings dir (an empty file = a ticked box, a short one = a menu choice), then the
// hand-made flag files in the app dir. Read before main() sets anything of its own.
static void logSettingsDir(const char* dir, const char* what, bool flagsOnly) {
    DIR* d = opendir(dir);
    if (!d) { printf("[Settings] %s (%s): not there\n", what, dir); return; }
    std::vector<std::string> items;
    struct dirent* e;
    while ((e = readdir(d)) != NULL) {
        if (nbt::report::skipFile(e->d_name)) continue;
        char path[512];
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        if (flagsOnly && st.st_size != 0) continue;
        char buf[nbt::report::kShowMax + 1];
        size_t got = 0;
        if (st.st_size > 0 && st.st_size <= nbt::report::kShowMax) {
            FILE* f = fopen(path, "r");
            if (f) { got = fread(buf, 1, sizeof(buf) - 1, f); fclose(f); }
        }
        buf[got] = 0;
        items.push_back(nbt::report::fileEntry(e->d_name, buf, got, (size_t)st.st_size));
    }
    closedir(d);
    std::sort(items.begin(), items.end());
    printf("[Settings] %s (%s): %u%s\n", what, dir, (unsigned)items.size(), items.empty() ? " - nothing set" : "");
    for (size_t i = 0; i < items.size(); ++i) printf("[Settings]   %s\n", items[i].c_str());
}
static void logSettingsAtStart() {
    std::vector<std::string> vars;
    for (char** e = environ; e && *e; ++e)
        if (!strncmp(*e, "NBT_", 4)) vars.push_back(*e);
    std::sort(vars.begin(), vars.end());
    printf("[Settings] NBT_ variables (%s and the starter): %u%s\n", nbt::confFile(nbt::kDaemonEnvName).c_str(),
           (unsigned)vars.size(), vars.empty() ? " - all defaults" : "");
    for (size_t i = 0; i < vars.size(); ++i) {
        const size_t eq = vars[i].find('=');
        const std::string name = vars[i].substr(0, eq);
        const std::string value = eq == std::string::npos ? std::string() : vars[i].substr(eq + 1);
        printf("[Settings]   %s=%s\n", name.c_str(), nbt::report::envValue(name.c_str(), value.c_str()).c_str());
    }
    logSettingsDir(nbt::dataDir(), "iDrive menu choices", false);
    if (strcmp(nbt::appDir(), nbt::dataDir()) != 0) logSettingsDir(nbt::appDir(), "flag files made by hand", true);
}

int main(int argc, char* argv[]) {
    // Hand install or NBTApps package (nbt_paths.hpp): from where we were started, before anything reads a setting.
    nbt::initPaths(argc > 0 ? argv[0] : NULL);
    // "Disable logging (performance test)": set before the log redirection below, so the printf traces too cost
    // only a write to /dev/null. Only without arguments: the one-shot commands below keep their output.
    if (argc <= 1) {
        g_noLog = nbt::noLogWanted(getenv("NBT_NO_LOG"), nbt::flagSet(nbt::kNoLogFlagName));
        if (g_noLog) stdoutToNull();
    }
    // pf_aa built in (src/pf_aa_embed.cpp): nbt-aad --pf-install | --pf-check | --pf-uninstall [--pf/--env/--backup f].
    // Before any of the daemon's start-up (log redirection, control port), so it never starts a second daemon.
    if (argc > 1 && !strncmp(argv[1], "--pf-", 5)) {
        static char mode[32];
        snprintf(mode, sizeof(mode), "--%s", argv[1] + 5);
        // nbt-aad.env and pf.bak live in the conf dir (nbt_paths.hpp): handed to pf_aa ahead of the caller's own
        // options, so a --env / --backup given here still wins (pf_aa takes the last one). On a hand install they are
        // pf_aa's own defaults, /opt/aa/nbt-aad.env and /opt/aa/pf.bak.
        static char envPath[160], bakPath[160];
        snprintf(envPath, sizeof(envPath), "%s", nbt::confFile(nbt::kDaemonEnvName).c_str());
        snprintf(bakPath, sizeof(bakPath), "%s", nbt::confFile(nbt::kPfBackupName).c_str());
        if (nbt::packaged()) nbt::makeDataDir();      // the conf dir is the data dir there
        static char optEnv[] = "--env", optBak[] = "--backup";
        char* pfArgv[64];
        int pfArgc = 0;
        pfArgv[pfArgc++] = argv[0];
        pfArgv[pfArgc++] = mode;
        pfArgv[pfArgc++] = optEnv;
        pfArgv[pfArgc++] = envPath;
        pfArgv[pfArgc++] = optBak;
        pfArgv[pfArgc++] = bakPath;
        for (int i = 2; i < argc && pfArgc < 63; ++i) pfArgv[pfArgc++] = argv[i];
        pfArgv[pfArgc] = NULL;
        int rc = nbt::pfaa::run(pfArgc, pfArgv);
        // Automatic install at start (pfAutoInstall below) follows what the driver did by hand: Uninstall PF Rules
        // turns it off for good, Install PF Rules turns it back on and clears an earlier failure.
        if (!strcmp(mode, "--uninstall") && rc == 0) touchMarker(nbt::confFile(kPfAutoOffName).c_str());
        if (!strcmp(mode, "--install")) {
            unlink(nbt::confFile(kPfAutoOffName).c_str());
            if (rc == 0) unlink(nbt::confFile(kPfAutoFailedName).c_str());
        }
        // Last line for the iDrive app: it cannot wait for us (the HMI ignores SIGCHLD), so it reads the result here.
        printf("pf_aa-exit: %d\n", rc);
        fflush(stdout);
        return rc;
    }
    // One-shot child of DIRECT mode (wfd_own.cpp): sets nbt-aad's passphrase on the car's Wi-Fi Direct group through
    // the car's connection manager. Started by the daemon with LD_LIBRARY_PATH=/opt/conn/lib; prints its own result.
    if (argc > 1 && !strcmp(argv[1], "--wfd-own")) return nbt::runWfdOwnCommand(argc, argv);
    if (argc > 1 && !strcmp(argv[1], "--wfd-own-status")) return nbt::runWfdStatusCommand();
    if (argc > 1 && !strcmp(argv[1], "--screenshot")) return nbt::runScreenshotCommand(argc, argv);
    if (argc > 1 && (!strcmp(argv[1], "--license") || !strcmp(argv[1], "--licence"))) {
        nbt::printNbtAadLicense();
        return 0;
    }
    nbt::installProcessGuards();   // first: line-buffered stdout, SIGPIPE ignored, fatal-signal report (setvbuf must precede any output)
    if (!ctlClaim()) {   // a daemon is already running (second start from the iDrive menu): its log is left alone
        printf("[Ctl] nbt-aad is already running: asked it to come to the front. Exiting.\n");
        return 0;
    }
    startLog();                    // NBT_LOG_FILE=<path> copies the log there instead of to a USB stick
    printf("====================================================\n");
    printf("  NBT-AAD: Native Wireless Android Auto Daemon      \n");
    printf("  Platform: BMW NBT Evo ID6 / Toyota GR Supra (J29) \n");
    printf("  OS: QNX Neutrino RTOS (ARMv7LE)                   \n");
    printf("  Build: " NBT_AAD_BUILD " (%s %s)\n", __DATE__, __TIME__);
    printHuVersion();
    printf("  Files: %s (app %s, settings %s, nbt-aad.env %s)\n", nbt::installName(), nbt::appDir(), nbt::dataDir(),
           nbt::confDir());
    if (nbt::alog::active())
        printf("  Log: RAM %s%s, copied to %s every 2 s\n", nbt::ramlog::kDaemonPath,
               nbt::envFlag("NBT_RAM_LOG") != 0 ? " (5 MB, then .old.log; restarts append)"
                                                : " off (NBT_RAM_LOG=0: only while a USB / file copy is open)",
               getenv("NBT_LOG_FILE") && *getenv("NBT_LOG_FILE") ? getenv("NBT_LOG_FILE")
                                                                  : "USB with Save logs to USB ticked");
    nbt::printNbtAadBannerNotice();
    printf("[Favourites] native key previews, colour settings and release refresh enabled\n");
    printf("====================================================\n");
    printf("----------------------------------------------------\n");
    logSettingsAtStart();

    ctlStart();

    signal(SIGINT,  signalHandler);
    signal(SIGTERM, signalHandler);
    // Identify this instance before any potentially blocking startup. "starting" is not a ready/idle daemon.
    writeUiRecord("starting", 0, false);
    if (startupStopRequested()) finishStartupStop();

    // Child processes (audioconn, LayerManagerControl, pfctl, arp, ifconfig) inherit our environment, which comes from
    // the HMI. The bootloop log showed `ldd:FATAL: Could not preload library libEGL_X.gpp.so` from audioconn and
    // every LayerManagerControl run prints `unknown symbol: kdMain referenced from libKD.so.1`, i.e. each child loads
    // the graphics stack it does not use. LD_PRELOAD is removed for all children by default since v1.9.69
    // (nbt_env.hpp childNoPreload); NBT_CHILD_NO_PRELOAD=0 keeps it. The daemon itself is already loaded and keeps
    // its libraries either way.
    {
        const char* pre = getenv("LD_PRELOAD");
        const bool strip = nbt::childNoPreload();
        printf("[Main] LD_PRELOAD=%s%s\n", pre ? pre : "(unset)",
               !pre ? "" : strip ? " -> removed for child processes (default; NBT_CHILD_NO_PRELOAD=0 keeps it)"
                                 : " -> kept for child processes (NBT_CHILD_NO_PRELOAD=0)");
        if (pre && strip) unsetenv("LD_PRELOAD");
    }

    // Drop the packet filter so the phone can reach the stock AA port (5277) on uap0, unless the PF rules are in
    // place (NBT_KEEP_PF=1, or installed automatically just now: pfAutoInstall).
    if (nbt::envFlag("NBT_KEEP_PF") != 1 && nbt::wirelessEnabled()) pfAutoInstall();
    if (nbt::envFlag("NBT_KEEP_PF") == 1) {
        printf("[Main] NBT_KEEP_PF=1: leaving packet filter untouched.\n");
    } else {
        int rc = system("pfctl -d");
        printf("[Main] 'pfctl -d' (disable packet filter) returned %d\n", rc);
    }
    if (startupStopRequested()) finishStartupStop();

    applyVehicleChoice();
    // Vehicle + panel profile (NBT_VEHICLE / NBT_SCREEN, else the car's carplay.ini, else the display's own size for
    // the screen, else Toyota 1280x480).
    // Parsed here, before any thread starts.
    const nbt::CarConfig& car = nbt::carConfig();
    {
        char clusterFlag[24];
        const char* prof = nbt::clusterProfile(clusterFlag, sizeof(clusterFlag));
        bool fromEnv = false;
        const bool on = nbt::applyKombiListDefault(car.make == nbt::MAKE_TOYOTA, prof, &fromEnv);
        printf("[KombiList] now playing list on the cluster: %s (%s)\n", on ? "on" : "off",
               fromEnv ? "NBT_KOMBI_LIST in nbt-aad.env"
               : on ? (strcmp(prof, "g30") ? "default on a J29: NBT_KOMBI_LIST=0 turns it off"
                                           : "default with the HUD profile BMW G-series: NBT_KOMBI_LIST=0 turns it off")
                    : "default off unless the car is a J29 Supra or the HUD profile is BMW G-series: NBT_KOMBI_LIST=1 "
                      "turns it on");
    }
    g_carplayIni = car.iniPath;                 // "" = no carplay.ini: the status line says so
    printf("[Car] vehicle %s (%s; Manufacturer=%s, logo %s), screen %dx%d (%s), carplay.ini %s%s%s%s\n",
           nbt::carMakeName(car.make), car.vehicleFrom,
           car.manufacturer.empty() ? "-" : car.manufacturer.c_str(), car.oemIcon.empty() ? "-" : car.oemIcon.c_str(), car.screenW, car.screenH, car.screenFrom,
           car.iniPath.empty() ? "not found" : car.iniPath.c_str(),
           car.coded.empty() ? "" : " (coded: ", car.coded.c_str(), car.coded.empty() ? "" : ")");
    {   // Wi-Fi Direct's last resort: the group name derived from the Car manufacturer and the VIN (alt_wifi.hpp)
        std::string tail, from;
        if (nbt::wfdVinTail(tail, from)) {
            const std::string d = nbt::wfdSsidFromBrandVin(nbt::carMakeName(car.make), tail);
            setenv("NBT_WFD_DERIVED_SSID", d.c_str(), 1);   // the --wfd-own child inherits it
            printf("[Wireless] Wi-Fi Direct name if the car names none: '%s' (brand %s from %s, last 5 of the VIN from %s)%s\n",
                   d.c_str(), nbt::carMakeName(car.make), car.vehicleFrom, from.c_str(),
                   strcmp(car.vehicleFrom, "default") == 0 ? ": Car manufacturer is Auto and there is no carplay.ini, "
                                                             "so Toyota is assumed - pick the manufacturer if that is wrong" : "");
        } else {
            printf("[Wireless] Wi-Fi Direct name: no VIN found to derive it from (NBT_VIN sets it)\n");
        }
    }
    printf("[Car] display (LayerManager screen 0): %dx%d, CarPlay picture coded %dx%d\n",
           car.dispW, car.dispH, car.iniW, car.iniH);
    if (nbt::vidNative())
        printf("[Car] phone canvas %dx%d shown 1:1 (NBT_VID_NATIVE): top-left %dx%d visible, MMR dst %dx%d, touch scale 1.000\n",
               nbt::videoCanvasWidth(), nbt::videoCanvasHeight(), nbt::canvasColsShown(), nbt::canvasRowsShown(), nbt::mmrDstWidth(), nbt::mmrDstHeight());
    else
        printf("[Car] phone canvas %dx%d scaled to fill the panel: top-left %dx%d visible, MMR dst %dx%d, touch scale %.3f\n",
               nbt::videoCanvasWidth(), nbt::videoCanvasHeight(), nbt::canvasColsShown(), nbt::canvasRowsShown(), nbt::mmrDstWidth(), nbt::mmrDstHeight(), nbt::touchScale());

    // 1. Initialize Video Pipeline (libscreen.so window at the panel size)
    nbt::VideoManager video;
    if (!video.init((uint32_t)car.screenW,
                    (uint32_t)car.screenH,
                    nbt::videoDecoderFps(), &startupStopRequested)) {
        printf("[Main] Warning: Video initialization encountered an issue.\n");
    }
    if (startupStopRequested()) {
        finishStartupStop(&video);
    }
    g_video = &video;

    // 2. Initialize the audio mode (audio/backend.hpp): the only place main depends on which one it is.
    nbt::A2iAudio a2i;
    nbt::BrowserAudio browser;
    nbt::BtAudio bt;
    const nbt::AudioMode audio_mode = nbt::audioMode();
    {
        const char* am = getenv("NBT_AUDIO_MODE");
        const bool set = (am && *am) || nbt::envFlag("NBT_AUDIO_BT") >= 0;
        printf("[Main] audio mode: %s (NBT_AUDIO_MODE=bt|browser|a2i%s)\n", nbt::audioModeName(audio_mode),
               set ? " from nbt-aad.env" : nbt::nativeAudioFlagSet() ? "; Use Native Audio instead of Bluetooth is on"
                                                                     : "; Use Native Audio instead of Bluetooth is off");
    }
    // Steering-wheel / control-port media keys go to the phone only when its media does not come over A2DP: in Bluetooth
    // mode the car's own AVRCP handling already owns those keys (audio/media_state.hpp, car/mfl.hpp).
    g_mediaKeysToPhone = audio_mode != nbt::AUDIO_MODE_BT;
    g_wheelMediaKeys = nbt::lciMediaKeysEnabled();
    printf("[Media] steering-wheel media keys: %s\n",
           g_wheelMediaKeys ? (nbt::nativeAudioActive() ? "on (native audio: always on; NBT_LCI_MEDIA in nbt-aad.env "
                                                          "overrides)"
                                                        : "on (Native Functionality Media Controls Restore)")
                            : "off (NBT_LCI_MEDIA=0, or NFC Media Controls off in Bluetooth mode)");
    printf("[CarPlay] CarPlay compatibility: %s - yield when CarPlay takes the screen: %s, factory CarPlay decoder "
           "context: %s, CarPlay window after a hand-over: %s\n",
           nbt::cpCompatEnabled() ? "on" : "off (tick CarPlay compatibility, or NBT_CP_COMPAT=1)",
           nbt::cpYieldOn() ? "on" : "off", nbt::cpPurgeOn() ? "destroyed (as before)" : "detached, re-attached afterwards",
           nbt::cpWinGroupOn() ? "in our window group (as before)" : "top-level");
    printf("[Media] now playing on %s, media keys to the phone: %s\n", kMediaFile,
           g_mediaKeysToPhone ? "on (audio mode is not Bluetooth)" : "off (audio mode is Bluetooth)");
    if (audio_mode == nbt::AUDIO_MODE_BROWSER) {
        // Media sink (ch 9) and GUIDANCE sink (ch 8) stay in the ServiceDiscovery and a SYSTEM_AUDIO sink (ch 16) is
        // added, so the phone sends all three streams here instead of to A2DP. The A2I pipeline is not opened; the
        // mic runs standalone like in Bluetooth mode.
        const nbt::BrowserConfig browser_cfg = nbt::readBrowserConfig();   // audio/config.hpp
        if (!browser.init(browser_cfg)) printf("[Browser] WARNING: the libasound shim is missing: AA audio will be silent\n");
        // Deferred acks (NBT_AA_DEFER_ACKS, default on): an AA audio frame is acked once the mixer has taken it, so
        // the phone is paced by the car's clock instead of running ahead on its own.
        const bool defer = browser_cfg.defer_acks;
        if (defer) {
            browser.setConsumedCallback(&onAudioConsumed, NULL);
            browser.setAckWindow(nbt::AudioAcks::window());   // the drift loop's target must cover it
        }
        g_session.setDeferredAudioAcks(defer);
        printf("[Browser] audio acks: %s (NBT_AA_DEFER_ACKS)\n", defer ? "once played (deferred)" : "on arrival");
        // Underflow reports (NBT_AA_UNDERFLOW_REPORT, default on): tell the phone when a stream ran dry (0x800b).
        const bool underflow = browser_cfg.underflow_reports;
        if (underflow) browser.setUnderflowCallback(&onAudioUnderflow, NULL);
        g_session.setUnderflowReports(underflow);
        printf("[Browser] underflow reports to the phone: %s (NBT_AA_UNDERFLOW_REPORT)\n", underflow ? "on" : "off");
        g_browserAudio = &browser;
        g_audioBackend = &browser;
    } else if (audio_mode == nbt::AUDIO_MODE_BT) {
        bt.init(nbt::readBtConfig());   // the car's Bluetooth source, NBT_BT_PLAY, NBT_SPEECH
        g_audioBackend = &bt;
    } else {
        if (!a2i.init()) {
            printf("[Main] Warning: Audio initialization encountered an issue.\n");
        }
        g_audioBackend = &a2i;
    }

    // 3. Input: the iDrive controller (ZBE) is read observe-only over MOSTSubSystem.DSYSMOSTServer by
    //    g_most and g_ccs (started below); iDrive keeps receiving every knob event itself.

    if (!dropIdrEnabled())
        printf("[Main] NBT_DROP_IDR=0: no keyframe request after a dropped video frame\n");
    // 3b. Volume overlay (NBT_VOL_OSD=1). Off by default: it creates an extra Screen window, so it is opt-in until the
    //     compositing is confirmed on the car. It mirrors the car's own volume (AudioMaster 0x20/0x0C08); there is no
    //     synthetic sweep and no env var for one.
    if (volOsdEnabled()) {
        printf("[VolOsd] will attach to the Android Auto window as a child when a phone connects\n");
    } else {
        printf("[VolOsd] off (NBT_VOL_OSD not set): the car's volume is decoded but nothing is drawn\n");
    }

    // Microphone upload is not wired into AA yet; leave callback unset so the
    // A2I uplink reader does not flood slog while debugging video bring-up.

    // Start all subsystems
    video.start();
    g_audioBackend->start();   // A2I mode: the playback workers

    // 4. Start Wireless TCP Server on the stock Android Auto port 5277 (override: NBT_AA_PORT)
    {
        const char* ep = getenv("NBT_AA_PORT");
        if (ep && *ep) g_aaPort = (uint16_t)atoi(ep);
    }
    nbt::TcpServer tcp_server(g_aaPort);
    tcp_server.setConnectionCallback(&onClientConnected, &tcp_server);
    g_session.setDisconnectCallback(&onSessionEnded, &tcp_server);
    g_session.setVideoFrameCallback(&onVideoFrame, &video);
    g_session.setCodecConfigCallback(&onCodecConfig, &video);
    g_session.setAudioFrameCallback(&onAudioFrame, NULL);
    g_session.setAudioStateCallback(&onAudioState, NULL);
    g_session.setVideoFocusCallback(&onVideoFocusRequest, NULL);
    g_session.setMicRequestCallback(&onMicRequest, NULL);
    g_session.setNavStatusCallback(&nbt::kombinav::KombiNav::navStatusCallback, &g_kombiNav);
    g_session.setMediaStatusCallback(&onMediaStatus, NULL);
    g_session.setPhoneCallCallback(&onPhoneCall, NULL);

    if (!tcp_server.start()) {
        printf("[Main] Fatal: Failed to start TCP server on port %u\n", (unsigned)g_aaPort);
        nbt::alog::stop(1000);
        return 1;
    }
    g_tcp = &tcp_server;
    g_kombiNav.start(&g_most);     // idle until "Turn arrows in cluster/HUD" (or NBT_KOMBI_NAV=1) is on; before
                                   // g_most starts: NBT_CLUSTER=6wa attaches to it
    char clusterFlag[24];
    const char* profile = nbt::clusterProfile(clusterFlag, sizeof(clusterFlag));
    const bool f15Wheel = car.make == nbt::MAKE_BMW && !strcmp(profile, "6wa-f15");
    // An explicit fallback setting or a measured BMW profile selects the two-second roll-and-press policy.
    g_useProfileWheelPolicy = f15Wheel || nbt::envFlag("NBT_MFL_WHEEL_FALLBACK") == 1;   // =0 must not count as on
    g_kombiMedia.start(audio_mode != nbt::AUDIO_MODE_BT, NULL, f15Wheel);
    if (nbt::ricown::KombiListClient::enabled()) {
        g_kombiList.setSelectHook(&onKombiListSelect, NULL);   // a 0x2C selection from the KOMBI, if one ever comes
        g_kombiList.start(nbt::ricown::KombiListClient::hostFromEnv(), nbt::ricown::KombiListClient::portFromEnv());
    }
    else
        printf("[KombiList] not started (off, see above)\n");
    if (audio_mode == nbt::AUDIO_MODE_BT)
        printf("[Gesture] two-finger gesture capture off: audio mode is Bluetooth (iDrive skips the phone itself)\n");
    else if (nbt::envFlag("NBT_GESTURE_SNIFF") == 0)
        printf("[Gesture] two-finger gesture capture off (NBT_GESTURE_SNIFF=0)\n");
    else
        g_gestureSniff.start(&onCameraGesture, NULL);
    {
        pthread_t t;
        if (pthread_create(&t, NULL, &mediaMailThread, NULL) == 0) pthread_detach(t);
    }
    nbt::g_fatal_hook = &nbt::kombinav::KombiNav::onFatalSignal;

    // 4b. Android Auto over USB (NBT_USB=1, experimental). Same user data as the TCP server, so its "session
    // active" state also covers a USB phone and the auto-connector stays quiet; startSession() picks the owner.
    nbt::UsbAccessory usb(&onUsbConnected, &tcp_server, &sessionOwner, NULL);
    if (nbt::usbEnabled()) {
        const char* usbEnv = getenv("NBT_USB");
        printf("[Main] Android Auto over USB: on (%s), through %s\n", usbEnv && *usbEnv ? "NBT_USB" : "Settings checkbox",
               nbt::usbDirectEnabled() ? "io-usb" : "/dev/oap* (NBT_USB_DIRECT=0)");
        if (usb.start()) g_usb = &usb;
        else printf("[Main] Android Auto over USB failed to start.\n");
    }
    {
        const char* offerEnv = getenv("NBT_USB_OFFER");
        if (offerEnv && *offerEnv && !nbt::usbOfferEnabled())
            printf("[Main] NBT_USB_OFFER=%s ignored: %s\n", offerEnv,
                   nbt::envFlag("NBT_USB_OFFER") != 1 ? "not a 1 / on / yes / true"
                   : nbt::usbEnabled() ? "Android Auto over USB (cable only) is selected"
                                       : "wireless is off (NBT_WIRELESS=0)");
    }
    if (!nbt::usbEnabled() && nbt::usbOfferEnabled()) {
        printf("[Main] NBT_USB_OFFER=1: Wi-Fi stays on; a phone on the USB cable gets USB when no session runs, and a "
               "\"switch to USB?\" popup during a Wi-Fi session (through %s)\n",
               nbt::usbDirectEnabled() ? "io-usb" : "/dev/oap* (NBT_USB_DIRECT=0)");
        if (usb.start()) g_usb = &usb;
        else printf("[Main] USB watcher failed to start: no USB offer this run.\n");
    }

    // 5. Initialize Bluetooth SDP Subsystem (Advertise Wireless AA UUID)
    nbt::BluetoothManager bluetooth;
    if (nbt::wirelessEnabledForTransport()) configureSppDirection();   // before the Bluetooth client attaches (it reads the mode)
    if (nbt::wirelessEnabledForTransport() && bluetooth.init()) {
        if (bluetooth.registerAndroidAutoSdp()) g_btMgr = &bluetooth;
    }

    if (nbt::envFlag("NBT_TOUCH_FWD") != 0 && !getenv("NBT_TOUCH_PROBE")) {   // default: forward touches to the phone
        const char* tp = getenv("NBT_TOUCH_PORT");
        uint16_t port = (tp && *tp) ? (uint16_t)atoi(tp) : 30567;
        if (!nbt::startTouchForward(port, &onTouchEvent, &g_session))
            printf("[Main] Touch forwarder failed to start.\n");
    } else if (getenv("NBT_TOUCH_PROBE")) {
        const char* tp = getenv("NBT_TOUCH_PORT");
        const char* ts = getenv("NBT_TOUCH_PROBE_SECS");
        nbt::startTouchProbe((uint16_t)(tp ? atoi(tp) : 30567), ts ? atoi(ts) : 60);
    }

    if (nbt::knobEnabled()) {
        if (!g_most.requireConsumer("knob", g_ccs.attach(g_most, nbt::car::readCcsConfig(), &onKnobEvent, &g_session)))
            printf("[Main] iDrive knob input failed to start.\n");
    } else {
        printf("[Main] iDrive knob input off (NBT_KNOB=0).\n");
    }
    // Registered unless NBT_FAVOURITE_PREVIEW=0. The Settings toggle is checked per frame instead
    // (favouriteBarOff), so switching it does not need a daemon restart.
    const bool favouritePreviewEnabled = nbt::envFlag("NBT_FAVOURITE_PREVIEW") != 0;
    if (nbt::envFlag("NBT_FAVOURITE_PROBE") > 0) {
        if (g_most.setTap(&onFavouriteProbe, NULL))
            printf("[FavProbe] on: every fb=0x15 MOST frame is logged. Touch the favourite keys now.\n");
        else
            printf("[FavProbe] the message tap is already taken\n");
    }
    if (favouritePreviewEnabled) {
        if (!g_most.requireConsumer("favourite touch", g_most.addRoute(0x15, 0x0c, 0xc02, nbt::most::kOpStatus, &onFavouriteTouch, NULL)))
            printf("[Favourites] touch route registration failed.\n");
        else
            printf("[Favourites] capture route 15/0C/0C02 registered (preview %s)\n",
                   favouriteBarOff() ? "off: Settings toggle" : "on");
    }

    // One binary: the overlay is a thread of this daemon (no helper process any more; NBT_FAVOURITE_INPROC is gone).
    if (nbt::envFlag("NBT_FAVOURITE_INPROC") == 0)
        printf("[Favourites] NBT_FAVOURITE_INPROC=0 is no longer used: the overlay is built into nbt-aad\n");
    g_favInProc = favouritePreviewEnabled;
    if (g_favInProc) {
        // #373: put this daemon's pid in the state record before the overlay thread first reads it (the main loop's
        // first write comes later). The record only: writeStatus() would cache a Wi-Fi Direct probe taken before the
        // network setup for 15 s and write Settings hints from settings not loaded yet. The thread also waits for its
        // pid (favourite_owner.hpp), so a failed seed only delays the bar.
        if (!writeUiRecord("starting", 0, false))
            printf("[Favourites] could not seed %s: the overlay waits for the main loop's first record\n", kUiStateFile);
        if (pthread_create(&g_favOverlayThread, NULL, favouriteOverlayThreadFn, NULL) == 0) {
            g_favOverlayRunning = true;
            printf("[Favourites] overlay in-process (built into nbt-aad)\n");
        } else {
            g_favInProc = false;
            printf("[Favourites] overlay thread failed to start (errno %d): no favourite bar this run\n", errno);
        }
    }
    // Driver input for the screen hand-over (overlay 4): attached whether or not the knob drives the phone.
    if (!g_most.requireConsumer("driver input", g_carInput.attach(g_most, nbt::car::readCcsConfig(), &onCarInput, NULL)))
        printf("[Main] driver input tracking failed to register.\n");
    // The car's volume is followed whether or not the knob is: it drives the overlay, not the phone.
    if (!g_most.requireConsumer("car clock", g_most.addRoute(nbt::kombinav::kCarClockFBlock, nbt::kombinav::kCarClockInst,
                                                              nbt::kombinav::kCarClockFkt, nbt::most::kOpStatus, &onCarClock, NULL)))
        printf("[Main] car clock route failed: the cluster clock uses the system time (UTC).\n");
    if (!g_most.requireConsumer("volume", g_carVolume.attach(g_most, &onCarVolume, NULL)))
        printf("[Main] car volume input failed to start.\n");
    if (nbt::phoneGpsEnabled()) {
        const char* pg = getenv("NBT_PHONE_GPS");
        printf("[Main] Use Phone GPS on (%s): the car's GPS and heading are not read; the phone uses its own GPS, "
               "compass and motion sensors.\n", pg && *pg ? "NBT_PHONE_GPS" : "Settings checkbox");
    } else if (!nbt::carGpsEnabled())
        printf("[Main] car GPS -> Android Auto off (NBT_CAR_GPS=0).\n");
    else if (!g_most.requireConsumer("GPS", g_gps.attach(g_most, nbt::car::readGpsAccuracyOverrideE3(), &onCarLocation, &onCarSatellites, &onCarCompass,
                           &g_session)))
        printf("[Main] car GPS failed to start.\n");
    nbt::car::CarVehicleCallbacks vehicle;
    vehicle.user = &g_session;
    if (nbt::carSpeedEnabled()) vehicle.speed = &onCarSpeed;
    else printf("[Main] car speed -> Android Auto off (NBT_CAR_SPEED=0).\n");
    if (nbt::carGearEnabled()) vehicle.gear = &onCarGear;
    else printf("[Main] car gear -> Android Auto off (NBT_CAR_GEAR=0).\n");
    if (nbt::carParkingBrakeEnabled()) vehicle.parkingBrake = &onCarParkingBrake;
    else printf("[Main] car parking brake -> Android Auto off (NBT_CAR_PARKING_BRAKE=0).\n");
    if (!g_most.requireConsumer("vehicle sensors", g_vehicle.attach(g_most, vehicle)))
        printf("[Main] car speed, gear and parking brake failed to start.\n");
    g_engineTemps.start(&onEngineTemps, NULL);   // idle (no MOST client) until the temperatures page is ticked
    if (nbt::radioTileEnabled()) {
        printf("[RadioTile] on (Settings checkbox or NBT_RADIO_TILE=1): the iDrive radio in the Android Auto media tile, "
               "channel 18\n");
        if (g_most.requireConsumer("radio tile", g_radioTap.attach(g_most, &onRadioChange, &g_session))) {
            g_session.setRadioTile(&g_radioTap);
            g_radioTileOn = 1;
            readTunerFile();
        }
    } else printf("[Main] radio tile -> Android Auto off (opt-in: Settings checkbox \"Show iDrive radio in Android Auto\" "
                  "or NBT_RADIO_TILE=1).\n");
    // NBT_CCS_DEBUG / NBT_CCS_ALL were the control-message loggers of the old ccs_input.cpp; the MOST client has one
    // logger for everything it sees now, so they turn that on.
    const bool ccsLogCompat = nbt::envFlag("NBT_CCS_DEBUG") == 1 || nbt::envFlag("NBT_CCS_ALL") == 1;
    if (ccsLogCompat && nbt::envFlag("NBT_MOST_LOG") != 1)
        printf("[Main] NBT_CCS_DEBUG / NBT_CCS_ALL are replaced by NBT_MOST_LOG=1: turning that on.\n");
    if ((nbt::envFlag("NBT_MOST_LOG") == 1 || ccsLogCompat) && !g_mostTrace.attach(g_most))
        printf("[Main] NBT_MOST_LOG: could not attach to the MOST client.\n");
    g_most.setRawLog(getenv("NBT_KNOB_RAW") != NULL);
    if (!g_most.start("NBTAAD_MOST"))
        printf("[Main] MOST unavailable: continuing Android Auto without MOST features.\n");

    if (nbt::wirelessEnabledForTransport()) {
        pthread_t wt;
        if (pthread_create(&wt, NULL, &wirelessThread, NULL) == 0) {
            pthread_detach(wt);
            printf("[Main] Wireless bring-up thread started (port %u)\n", (unsigned)g_aaPort);
        }
        if (wfdOwnMode() && nbt::wfdWatchSec() > 0) {
            pthread_t ww;
            if (pthread_create(&ww, NULL, &wfdWatchThread, NULL) == 0) pthread_detach(ww);
        }
    } else {
        printf("[Main] Wireless off (%s): outbound phone scanner mode.\n",
               nbt::usbEnabled() ? "Android Auto over USB is selected, so Wi-Fi is not offered" : "NBT_WIRELESS=0");
    }

    printf("[Main] Daemon running. Press Ctrl+C to terminate.\n");

    // Daemon main loop. The overlay follows the session: up while a phone session is running, down
    // (iDrive visible) otherwise. This is the only place that calls setVisible() while the daemon runs,
    // so the 3-5 system() calls of two transitions cannot interleave, stop() cannot race them, and a
    // session that dies right after it started cannot leave the overlay on top of iDrive.
    // Default (known-good on the car): the overlay stays up for the whole daemon run.
    // NBT_HIDE_IDLE=1 gives iDrive back while no phone is connected (hide/show cycle is UNTESTED).
    // Give iDrive the screen while no phone session is up (default since v1.6.5: a dropped link must not leave the
    // last frame on screen). NBT_HIDE_IDLE=0 keeps the overlay up for the whole daemon run (old behaviour).
    const bool hide_idle = nbt::envFlag("NBT_HIDE_IDLE") != 0;        // default on; NBT_HIDE_IDLE=0 keeps the overlay up
    const bool gear_action = nbt::envFlag("NBT_GEAR_ACTION") != 0;    // default on; NBT_GEAR_ACTION=0 ignores the gear
    const int gear_reverse = (int)nbt::envHex("NBT_GEAR_REVERSE", 2);   // CDS driving.gear value for R (verify in the log)
    const bool reverse_focus = nbt::envFlag("NBT_REVERSE_FOCUS") == 1; // also tell the phone it lost the screen in R
    readGearFile();
    readPdcFile();
    readDayNightFile();
    const bool pdc_action = nbt::envFlag("NBT_PDC_ACTION") != 0;       // default on; NBT_PDC_ACTION=0 ignores park assist
    g_viewReverse = gear_action ? gear_reverse : -2;
    g_viewPdc = pdc_action;
    bool was_park = false;
    bool was_camera = false;
    bool camera_dismissed = false; // iDrive Android Auto entry chosen over a camera view: AA until that view closes
    bool park_dismissed = false;   // iDrive Android Auto entry chosen while park assist is active: AA until it ends
    // Manual gearbox (feature request 2026-10-31): reverse -> neutral + handbrake leaves park assist (and with it
    // iDrive's parking view) up, since only P or driving off ends it. NBT_NEUTRAL_RESUME_S=<s> (default 5, 0 = off)
    // brings Android Auto back after that many seconds in neutral straight after reverse, as if the driver had picked
    // the iDrive Android Auto entry. NBT_GEAR_NEUTRAL: gear code for N (default 1). Not car-verified.
    const uint32_t neutral_resume_ms = (uint32_t)nbt::envHex("NBT_NEUTRAL_RESUME_S", 5) * 1000u;
    const int gear_neutral = (int)nbt::envHex("NBT_GEAR_NEUTRAL", 1);
    nbt::NeutralResume neutral_resume;
    bool neutral_wait_logged = false;
    if (neutral_resume_ms)
        printf("[Gear] manual gearbox: Android Auto comes back %u s after reverse -> neutral (gear %d) "
               "(NBT_NEUTRAL_RESUME_S, 0 = off)\n", neutral_resume_ms / 1000u, gear_neutral);
    printf("[Main] Screen ownership: reverse gear value %d (%s), exit-to-iDrive via the phone's car icon, "
           "back via the iDrive Android Auto entry.\n", gear_reverse, gear_action ? "on" : "off (NBT_GEAR_ACTION=0)");
    bool overlay_on = false;              // video.init() leaves the window hidden
    bool was_active = false;
    bool was_reverse = false;
    bool was_dm_peek = false;
    bool reverse_dismissed = false; // the driver left the reverse view for Android Auto: AA until the gear changes
    bool force_show = false;
    int reassert_ticks = -1;     // >= 0: ticks since the overlay came back up from the iDrive entry / park / reverse
    int active_ticks = 0;
    bool diag_done = false;
    const bool mic_on = nbt::micEnabled();
    nbt::MicUplink mic(&onMicData, NULL);   // the standalone uplink (every mode but A2I, which has its own)
    bool mic_live = false;
    unsigned log_sync_ticks = 0;
    printf("[Mic] car microphone for the Assistant: %s%s%s\n", mic_on ? "on" : "off (NBT_MIC=0 or ",
           mic_on ? "" : nbt::appFile(nbt::kMicDisableName).c_str(), mic_on ? "" : ")");
    g_micGain.configure(nbt::micGainConfigFromEnv());
    {
        char gain_summary[160];
        printf("[Mic] uplink gain: %s\n", nbt::micGainSummary(gain_summary, sizeof(gain_summary), g_micGain.config()));
    }
    // A re-open within this window skips the AudioMatrix ramp (~200-300 ms of digital zeros at the head of the
    // uplink, seen in the car log): Gemini opens and closes the mic for every turn of a conversation.
    const uint32_t mic_grace_ms = (uint32_t)nbt::envRange("NBT_MIC_SCENARIO_GRACE_MS", 2000, 0, 10000);
    bool mic_off_pending = false;
    uint32_t mic_off_ms = 0;
    g_audioBackend->setMicCallback(&onMicData, NULL);
    nbt::VoiceScenario voice;   // default on (NBT_VOICE_SCENARIO=0 disables): AudioMatrix mic scenario while the phone has the mic open
    if (mic_on) voice.init();
    const char* ui_state = "";
    int ui_overlay = -1;
    int ui_favouritePeek = -1;
    int ui_favouriteMask = -1;
    int night_posted = -1;
    // CarPlay hand-off: 2.5 s without an Android Auto session -> decoder context gets CarPlay's settings (an iPhone
    // taking over right away gets an unzoomed picture). Any later Android Auto connection rebuilds the Android Auto
    // context first (prepareForSession), so a quick reconnect is safe too. Only once the context exists.
    int cp_idle_ticks = 0;
    unsigned cp_live_ticks = 0;
    int cp_1280_last = -1;       // surface 1280's visibility at the last CarPlay check while Android Auto was minimized
    uint32_t most_health_ms = monoMs();
    while (g_running) {
        for (int w = 0; w < 5 && !g_mainWake && g_running && !driveModePeekDue(); ++w)
            usleep(50000);   // 250 ms tick, cut short on a wake or when a driving-mode step-aside is due
        g_mainWake = 0;
        if (monoMs() - most_health_ms >= 60000u) {
            most_health_ms = monoMs();
            g_most.logHealth();
            g_kombiNav.logHealth();
        }
        bool act = g_session.isActive();
        if (act || g_sessionActive) cp_idle_ticks = 0;
        else if (++cp_idle_ticks == 10 && nbt::VideoManager::cpHandoff()) video.retuneForCarPlay();
        {
            int n = dayNightToNight(g_dayNight);           // -1: no change / invalid, keep what the phone has
            if (n >= 0 && n != night_posted) {
                printf("[Night] car is in %s mode: Android Auto %s\n", n ? "night" : "day", n ? "dark theme" : "light theme");
                g_session.postNightMode(n != 0);
                g_kombiNav.postNightMode(n != 0);
                night_posted = n;
            }
        }
        {
            const char* st = act ? "connected" : ((g_btLink || g_sessionActive) ? "connecting" : "idle");
            uint32_t mp = g_keyToPhoneMs;
            bool menuRecent = mp && (uint32_t)(monoMs() - mp) < 3000u;   // a hard key went to the phone
            if (mp && !menuRecent) g_keyToPhoneMs = 0;
            uint32_t ci = g_carInputMs;
            bool inputRecent = ci && (uint32_t)(monoMs() - ci) < 3000u;   // the driver touched a car control
            if (ci && !inputRecent) g_carInputMs = 0;
            uint32_t ki = g_knobInputMs;
            bool knobRecent = ki && (uint32_t)(monoMs() - ki) < 3000u;    // only the knob turned / pushed
            if (ki && !knobRecent) g_knobInputMs = 0;
            // A pending hide is handled further down this tick: report it now (0) rather than as car input (4).
            int ov = (g_inputToPhone && !g_hideReq)
                         ? (g_backState == 1 ? 2 : (menuRecent ? 3 : (inputRecent ? 4 : (knobRecent ? 5 : 1)))) : 0;
            // The hint (refused links, Bluetooth state, no-join) changes without a menu state change: refresh the
            // status and hint files once a second so the iDrive row follows (v1.9.115).
            if (++s_statusTick >= 4) { s_statusTick = 0; writeStatus(st); }
            const uint32_t sb = g_browserAudio ? g_browserAudio->lastBuildMs() : 0u;
            const bool sbChanged = sb != g_srcBuildMs;
            g_srcBuildMs = sb;
            if (strcmp(st, ui_state) != 0 || ov != ui_overlay || ui_favouritePeek != (int)g_favouritePeek ||
                ui_favouriteMask != (int)g_favouriteTouchMask || sbChanged) {
                writeUiState(st, ov, g_favouritePeek != 0);
                s_statusTick = 0;
                if (strcmp(st, ui_state) != 0) printf("[UiState] iDrive menu entry: %s\n", st);
                ui_state = st;
                ui_overlay = ov;
                ui_favouritePeek = (int)g_favouritePeek;
                ui_favouriteMask = (int)g_favouriteTouchMask;
            }
        }
        // The A2I uplink is opened on the phone's first mic request and then kept running until the session ends;
        // while the phone has the mic closed the session simply drops the PCM. Opening/closing the endpoint per
        // Assistant request preceded a full head-unit reset on the car (2026-10-24, 2nd open of the session), and
        // the known-stable M2 build kept its A2I endpoints open for the whole run.
        int mr = 0;
        bool mic_ev = popSlot(g_micQ, &g_micN, &mr);
        // Scenario first: the AudioMatrix routes the processed car mic into the AirPlay uplink our capture reads.
        if (mr == 1 && mic_on && act) {
            voice.activate("phone opened the mic");
            g_micGain.reset();                 // every turn starts from the trim, the AGC climbs again
            mic_off_pending = false;
        } else if (mr == 2) {
            if (mic_grace_ms) { mic_off_pending = true; mic_off_ms = monoMs(); }
            else voice.deactivate("phone closed the mic");
        }
        if (mic_off_pending && (uint32_t)(monoMs() - mic_off_ms) >= mic_grace_ms) {
            mic_off_pending = false;
            voice.deactivate("phone closed the mic (grace over)");
        }
        // Bluetooth: re-request the car's BT source for the reply (NBT_BT_REFOCUS) and snapshot the car's audio
        // connections. Browser: ask for the browser source again in case the voice scenario moved the car off it.
        if (mr == 1 && act) g_audioBackend->onMicOpened();
        if (mr == 2 && act) g_audioBackend->onMicClosed();
        if (!act && voice.active()) { voice.deactivate("session ended"); mic_off_pending = false; }
        if (mr == 1 && mic_on && act && !mic_live) {
            bool ok = g_audioBackend->startMic(mic);
            printf("[Mic] phone opened the mic: capture %s (kept open until the session ends)\n", ok ? "started" : "FAILED");
            mic_live = ok;
        } else if (mic_ev) {
            printf("[Mic] phone %s the mic (capture %s)\n", mr == 1 ? "opened" : "closed", mic_live ? "running" : "not running");
        }
        if (mic_live && !act) {
            g_audioBackend->stopMic(mic);
            printf("[Mic] capture stopped (session ended)\n");
            mic_live = false;
        }
        ++log_sync_ticks;
        // 10 min up: not part of a bootloop
        if (log_sync_ticks == 2400 && unlink(nbt::dataFile(kBootGuardName).c_str()) == 0)
            printf("[Main] running for 10 min: autostart bootloop guard cleared\n");
        if (act != was_active) g_carPlayShown = 0;
        if (act && !was_active) { g_userExit = 0; g_carExit = 0; }   // a new phone session comes up in Android Auto
        if (g_backState == 1 && (uint32_t)(monoMs() - g_backDownMs) >= backHoldMs()) {
            // Car-side minimize, like reverse: only the overlay goes down. Telling the phone (unrequested UNFOCUSED,
            // NBT_BACK_HOLD_FOCUS=1) can make it ask for the screen right back, which re-showed AA at once.
            g_backState = 2;
            g_userExit = 1;
            g_carExit = 1;
            if (act && nbt::envFlag("NBT_BACK_HOLD_FOCUS") == 1) g_session.postVideoFocus(false);
            printf("[Focus] BACK held %u ms: minimizing Android Auto, iDrive gets the screen\n", backHoldMs());
        }
        int ff = 0;
        if (popSlot(g_focusQ, &g_focusN, &ff)) {
            if (ff == 1 && g_carExit) {
                printf("[Focus] phone asked for the screen while minimized by BACK hold: ignored (use the iDrive entry)\n");
            } else {
                g_userExit = (ff == 2) ? 1 : 0;
                printf("[Focus] %s\n", ff == 2 ? "driver exited Android Auto: iDrive gets the screen" : "phone took the screen back");
            }
        }
        if (g_hideReq) {                                 // like MENU leaving native CarPlay: only the iDrive entry undoes it
            g_hideReq = 0;
            g_userExit = 1;
            g_carExit = 1;
            printf("[Focus] iDrive left the Android Auto screen (hard key): minimizing Android Auto\n");
        }
        if (g_showReq) {                                 // iDrive Android Auto entry selected
            g_favouritePreview.cancel();
            g_showReq = 0;
            g_userExit = 0;
            g_carExit = 0;
            g_carPlayShown = 0;
            if (act) g_session.postVideoFocus(true);     // phone resumes projecting (it may have paused while native)
            printf("[Focus] iDrive entry selected: back to Android Auto%s\n", act ? "" : " (no phone session yet)");
            force_show = true;                           // re-assert even if we think it is up (HMI may have reordered layers)
            if (g_showFromView) {                        // whatever is still active, iDrive shows our page now
                g_showFromView = 0;
                if (gear_action && g_gear == gear_reverse) reverse_dismissed = true;
                if (pdc_action && pdcActive(g_pdc)) park_dismissed = true;
                printf("[Focus] the view was left with BACK: Android Auto stays until the next one\n");
            }
            if (was_park) { park_dismissed = true; printf("[Park] Android Auto chosen during park assist: kept until it ends\n"); }
            if (was_camera) { camera_dismissed = true; printf("[Camera] Android Auto chosen over the camera view: kept until it closes\n"); }
        }
        const bool reverse_raw = gear_action && g_gear == gear_reverse;
        if (!reverse_raw) reverse_dismissed = false;
        bool reverse = reverse_raw && !reverse_dismissed;
        if (reverse != was_reverse) {
            printf("[Gear] %s\n", reverse ? "REVERSE: overlay down for the camera" : "out of reverse: restoring");
            if (reverse_focus && act && !g_userExit) g_session.postVideoFocus(!reverse);
            was_reverse = reverse;
        }
        bool park_raw = pdc_action && pdcActive(g_pdc);
        bool neutral_due = neutral_resume.update(gear_action ? (int)g_gear : -1, gear_reverse, gear_neutral, upMs(),
                                                 neutral_resume_ms);
        if (neutral_resume.waiting() && !neutral_wait_logged) {
            neutral_wait_logged = true;
            printf("[Gear] [%9.3f] reverse -> neutral: Android Auto back in %u s if it stays in neutral\n", upSec(),
                   neutral_resume_ms / 1000u);
        } else if (!neutral_resume.waiting()) {
            neutral_wait_logged = false;
        }
        if (neutral_due) {
            if (g_userExit) {
                printf("[Gear] [%9.3f] %u s in neutral after reverse: Android Auto stays minimized (driver exited it)\n",
                       upSec(), neutral_resume_ms / 1000u);
            } else {
                printf("[Gear] [%9.3f] %u s in neutral after reverse: back to Android Auto%s\n", upSec(),
                       neutral_resume_ms / 1000u, park_raw ? " over the park-assist view" : "");
                if (park_raw) park_dismissed = true;     // like the iDrive entry during park assist: AA until it ends
                force_show = true;                       // re-assert even if we think it is up (HMI may have raised the camera)
                if (act && !overlay_on) g_session.postVideoFocus(true);   // phone resumes projecting if it paused
            }
        }
        if (!park_raw) park_dismissed = false;
        bool park = park_raw && !park_dismissed;
        if (park != was_park) {
            printf("[Park] %s\n", park ? "PARK ASSIST active: iDrive gets the screen for the parking view"
                                        : "park assist off: restoring");
            if (reverse_focus && act && !g_userExit) g_session.postVideoFocus(!park && !reverse);
            was_park = park;
        }
        const bool camera_raw = g_camera > 0;
        if (!camera_raw) camera_dismissed = false;
        const bool camera = camera_raw && !camera_dismissed;
        if (camera != was_camera) {
            printf("[Camera] %s\n", camera ? "iDrive camera view up: overlay down for the camera"
                                            : "camera view closed: restoring");
            if (reverse_focus && act && !g_userExit) g_session.postVideoFocus(!camera && !park && !reverse);
            was_camera = camera;
        }
        // CarPlay taking the screen while an Android Auto session is still open (iPhone joins while the Android phone
        // stays connected, MINI tester 2026-10-29): CarPlay plays through our decoder context, so without its factory
        // settings it opens zoomed (the hand-off retune used to run only after the AA session ended). While Android
        // Auto is minimized we keep surface 1280 hidden; when it turns visible anyway, iDrive is showing CarPlay on it.
        // On Android Auto's own surface (v1.9.20) we never hide 1280, and iDrive may leave it visible after a CarPlay
        // session: only a change from hidden to visible while Android Auto is minimized counts there.
        // NBT_CP_LIVE_RETUNE=0 disables. Not car-verified.
        bool cp_shows = false;
        if (overlay_on || !act || g_favouritePeek) cp_1280_last = -1;
        else if (cpLiveRetune() && video.hasWindow() && (++cp_live_ticks % 8) == 0 && !video.decoderInCarPlayMode()) {
            int v = nbt::VideoManager::surface1280Visible();
            cp_shows = v == 1 && (nbt::VideoManager::sharesCarPlaySurface() || cp_1280_last == 0);
            cp_1280_last = v;
        }
        if (cp_shows && cpYieldEnabled()) {
            printf("[Main] CarPlay took the screen while Android Auto is still connected: Android Auto yields to CarPlay "
                   "completely (session ended, decoder context and windows released, nbt-aad stops; the Android Auto "
                   "entry starts it again; CarPlay compatibility / NBT_CP_YIELD)\n");
            g_userExit = 1;
            g_carExit = 1;                               // nothing may cover CarPlay on the way out
            g_session.postVideoFocus(false);             // phone stops streaming at once
            g_cpYielded = 1;
            g_running = 0;                               // the clean shutdown below releases everything
        } else if (cp_shows) {
            printf("[Main] CarPlay took the screen while Android Auto is still connected: giving the decoder CarPlay's "
                   "settings (the Android Auto entry brings Android Auto back)\n");
            g_userExit = 1;
            g_carExit = 1;                               // the phone asking for the screen must not cover CarPlay
            g_carPlayShown = 1;                          // nor do COM / MEDIA / NAV / MAP: they are iDrive's until then
            g_session.postVideoFocus(false);             // phone stops streaming; FOCUSED on return makes it restart
            video.retuneForCarPlay();
        }
        // Driving mode changed (checkbox on): step aside like reverse, for a fixed time.
        uint32_t dmu = g_dmPeekUntil, dmf = g_dmPeekFrom, dmnow = upMs();
        bool dm_peek = dmu != 0 && (int32_t)(dmu - dmnow) > 0 && (int32_t)(dmnow - dmf) >= 0;
        g_dmShown = dm_peek ? 1 : 0;
        if (dm_peek != was_dm_peek) {
            printf("[DriveMode] [%9.3f] %s\n", upSec(), dm_peek ? "Android Auto steps aside for iDrive's driving-mode display"
                                                                 : "driving-mode display time over: restoring Android Auto");
            was_dm_peek = dm_peek;
        }
        ensureVolOsd(video);   // the pill reads the panel size from the projection window
        syncVolOsdSurface(video);
        video.pollScreenEvents();   // mm-renderer's window joining our group (logged; used by NBT_MMR_WIN_HIDE=1)
        video.serviceAaSurface();   // Android Auto's own LayerManager surface: shown once LayerManager has made it
        // Decoder rebuilt on the way back: frames are held until the phone's keyframe. None within 2 s: cycle the video
        // focus (UNFOCUSED, FOCUSED a tick later), twice; after 6 s pass frames on rather than stay black.
        if (g_idrWaitMs) {
            uint32_t w = monoMs() - g_idrWaitMs;
            if (!video.waitingForKeyframe()) {
                printf("[Main] picture back after the decoder rebuild (%u ms)\n", w);
                g_idrWaitMs = 0;
            } else if (!act || w >= 6000u) {
                video.releaseKeyframeWait();
                g_idrWaitMs = 0;
            } else if (g_idrAsks < 4 && w >= (uint32_t)(2000u + 2000u * (g_idrAsks / 2) + 500u * (g_idrAsks & 1))) {
                // off 2.0 s, on 2.5 s, off 4.0 s, on 4.5 s: always back on FOCUSED before the 6 s release
                bool focus = (g_idrAsks & 1) != 0;
                if (!focus) printf("[Main] no keyframe %u ms after the decoder rebuild: asking the phone again (video focus off/on)\n", w);
                g_session.postVideoFocus(focus);
                ++g_idrAsks;
            }
        }
        bool want = (hide_idle ? act : true) && !g_userExit && !reverse && !park && !camera && !dm_peek;
        bool favouritePeek = favouritePreviewEnabled &&
            g_favouritePreview.step(monoMs(), want && act, overlay_on, g_most.state() == nbt::most::kUp);
        if (favouritePeek != (g_favouritePeek != 0))
            printf("[Favourites] native preview %s\n", favouritePeek ? "shown (touch)" : "finished");
        g_favouritePeek = favouritePeek ? 1 : 0;
        if (want && act && !overlay_on && (video.decoderInCarPlayMode() || video.decoderParked())) {
            printf("[Main] back to Android Auto after %s: rebuilding the decoder context\n",
                   video.decoderParked() ? "iDrive (overlay had surface 1280)" : "CarPlay");
            if (video.decoderParked()) { g_idrWaitMs = monoMs() | 1u; g_idrAsks = 0; }
            video.prepareForSession();
            g_session.postVideoFocus(true);
        }
        // A video frame was lost (queue full, or mdev did not take it): everything up to the phone's next keyframe
        // decodes against the missing one. Ask for a keyframe the way the decoder rebuild above does (video focus off,
        // on again 500 ms later): at most once in 10 s, not in a session's first 5 s, not while iDrive has the screen.
        {
            const bool settled = act && overlay_on && !g_idrWaitMs && upSec() - g_sessionStartS >= 5.0;
            const nbt::KeyframeAsk::Action ka =
                g_keyframeAsk.step(monoMs(), dropIdrEnabled() && video.keyframeWanted(), want && settled, want && act, act);
            if (ka == nbt::KeyframeAsk::kFocusOff) {
                printf("[Main] [%9.3f] a video frame was dropped: asking the phone for a keyframe (video focus off/on)\n",
                       upSec());
                video.clearKeyframeWanted();
                g_session.postVideoFocus(false);
            } else if (ka == nbt::KeyframeAsk::kFocusOn) {
                g_session.postVideoFocus(true);
            }
        }
        g_inputToPhone = (want && act) ? 1 : 0;
        g_cameraChosen = camera_dismissed;
        g_parkChosen = park_dismissed;
        g_reverseChosen = reverse_dismissed;
        publishKeyOwner();
        serviceUsbOffer(video, want && act);   // NBT_USB_OFFER: the "switch to USB?" popup
        nbt::setTouchOwned(g_inputToPhone != 0);      // UDP 30567 goes back to the HMI whenever iDrive has the screen
        const bool previewGeometryChanged = video.setFavouritePreview(want && favouritePeek);
        if (previewGeometryChanged && !favouritePeek) {
            // Invalidate captures before removing their composition, so a completing capture
            // cannot see the old touch state and post the strip again during release.
            writeUiState(act ? "connected" : ui_state, g_inputToPhone ? 1 : 0, false);
        }
        if (want != overlay_on || (force_show && want)) {
            // The pill's surface 1281 leaves with the picture (the hide order holds neither), so the decoder stays
            // open: no close/rebuild, no keyframe wait, no grey picture (v1.9.15-v1.9.17 needed those only because the
            // pill was surface 1280). setShown: no pill drawn while iDrive has the screen.
            video.setVisible(want);
            g_volumeOsd.setShown(want);
            overlay_on = want;
            reassert_ticks = want ? 0 : -1;
        } else if (want && previewGeometryChanged) {
            video.refreshFavouritePreview();
        }
        if (previewGeometryChanged) {
            // Publish the completed composition now, not on the following 250 ms tick.
            writeUiState(act ? "connected" : ui_state, g_inputToPhone ? 1 : 0, g_favouritePeek != 0);
            ui_overlay = g_inputToPhone ? 1 : 0;
            ui_favouritePeek = (int)g_favouritePeek;
            ui_favouriteMask = (int)g_favouriteTouchMask;
        }
        force_show = false;
        // Coming back mid-session (iDrive entry, end of park assist / reverse), the iDrive app puts iDrive on its blank
        // Android Auto state about a second later and the HMI can raise its own surface over ours on that state change:
        // car 2026-10-28 (nbt-aad-23) came back black after a BACK-hold minimize. Re-assert ~2 s and ~5 s later, the
        // same thing the session start does.
        if (reassert_ticks >= 0) {
            ++reassert_ticks;
            if (!want || !overlay_on) reassert_ticks = -1;
            else if (reassert_ticks == 8 || reassert_ticks == 20) {
                printf("[Main] Re-asserting overlay (%d s after it came back).\n", reassert_ticks / 4);
                video.setVisible(true);
                if (reassert_ticks == 20) reassert_ticks = -1;
            }
        }
        if (act) {
            if (!was_active) {
                // The HMI / LayerManager may have rearranged layers and window order since the daemon
                // started (minutes ago, with iDrive in use): put our window back on top for the session.
                active_ticks = 0;
                if (want) {
                    printf("[Main] Session active: re-asserting overlay (window z-order + LayerManager).\n");
                    video.setVisible(true);
                    overlay_on = true;
                }
            }
            ++active_ticks;
            if (active_ticks == 20 && want) {   // ~5 s in: again, in case the HMI reacted to the new source
                printf("[Main] Re-asserting overlay (5 s into the session).\n");
                video.setVisible(true);
            }
            // Window/LayerManager dump ~8 s in: opt-in now (NBT_DIAG=1). Its `cat /dev/screen/<pid>/*/*` pulled ~200
            // lines of screen/slog output into the log right where the Toyota-icon and reverse tests start.
            if (active_ticks == 32 && !diag_done && getenv("NBT_DIAG")) {   // ~8 s in
                diag_done = true;
                pthread_t dt;
                if (pthread_create(&dt, NULL, &diagThread, NULL) == 0) pthread_detach(dt);
            }
        } else {
            active_ticks = 0;
        }
        was_active = act;
    }

    // Cleanup & graceful teardown
    // Every step is timed: the iDrive app sends SIGTERM 3 s after 'quit' and SIGKILL (no clean-up) 10 s after, and
    // the tester logs (2026-10-29) needed SIGTERM on every Force Stop, so the slow step has to show in the log.
    const double t0 = upSec();
    printf("[Main] [%9.3f] Shutdown requested, stopping subsystems...\n", t0);
    publishKeyOwner(true);     // every key is iDrive's from here on
    nbt::alog::urgentFlush();   // USB copy + fsync now: SIGKILL (or the power) may come before the teardown ends
    if (g_favInProc) {
        nbt::favouriteOverlayStop();
        if (g_favOverlayRunning) pthread_join(g_favOverlayThread, NULL);
    }
    g_btMgr = NULL;            // no Bluetooth service re-registration from the wireless thread while shutting down
    g_audioBackend->cancelPending();   // no queued audioconn starts while we tear down
    video.setVisible(false);   // give iDrive back first: any of the stop() calls below may block
    g_volumeOsd.setShown(false);
    g_usbOfferOsd.setSecondsLeft(0);
    printf("[Main] [+%.2f s] overlay hidden\n", upSec() - t0);
    if (mic_live) g_audioBackend->stopMic(mic);
    voice.deactivate("shutdown");   // never leave the car mic scenario active behind us
    g_gestureSniff.stop();
    g_kombiMedia.stop();
    g_kombiList.stop();             // closes our pop-up and disposes the list instance
    g_kombiNav.stop();              // clears a cluster/HUD arrow (one quick attempt)
    printf("[Main] [+%.2f s] cluster/HUD arrows stopped\n", upSec() - t0);
    tcp_server.stop();         // no more onClientConnected -> no session can start behind our back
    printf("[Main] [+%.2f s] listener stopped\n", upSec() - t0);
    // Before usb.stop(), which takes the link away. A phone that isn't told keeps streaming into the void and ignores
    // the next daemon's session. Wireless phones just reconnect, so they are not told to quit - except when yielding to
    // CarPlay: then the Android phone is told the session is over, so it does not keep trying for the screen.
    if (g_owner.get() == nbt::kTransportUsb || (g_cpYielded && g_session.isActive())) {
        const bool answered = g_session.byeAndWait(kUsbByeWaitMs);
        printf("[Main] [+%.2f s] %s session: %s\n", upSec() - t0, g_owner.get() == nbt::kTransportUsb ? "USB" : "wireless",
               answered ? "ended by the phone" : "no answer to the ByeByeRequest");
    }
    g_usb = NULL;              // the wireless thread stops asking it
    usb.stop();                // no new USB session either; ends the USB bridge (and with it a USB session)
    printf("[Main] [+%.2f s] USB accessory stopped\n", upSec() - t0);
    g_session.stop();
    printf("[Main] [+%.2f s] session stopped\n", upSec() - t0);
    g_video = NULL;
    nbt::AudioBackend* audio_backend = g_audioBackend;
    g_audioBackend = NULL;
    audio_backend->stop();
    video.stop();
    printf("[Main] [+%.2f s] video stopped\n", upSec() - t0);

    if (g_ctlFd >= 0) close(g_ctlFd);
    unlink(kUiStateFile);   // plugin falls back to the plain "Android Auto" entry
    unlink(nbt::dataFile(kBootGuardName).c_str());   // clean exit: the app's autostart bootloop guard starts from zero
    printf("[Main] [%9.3f] nbt-aad shutdown complete (%.2f s)%s.\n", upSec(), upSec() - t0,
           g_cpYielded ? ": yielded to CarPlay (decoder context, windows and window group released)" : "");
    {
        const nbt::alog::Stats ls = nbt::alog::stats();
        printf("[Log] this run: %llu bytes logged to RAM, %llu not kept (NBT_RAM_LOG=0 without a copy, or a failed "
               "rotation), %llu lines dropped (queue full), %llu bytes copied to USB, %llu not copied (copier a whole "
               "file behind), %u RAM rotations\n", (unsigned long long)ls.ram_bytes,
               (unsigned long long)ls.ram_discarded, (unsigned long long)ls.lines_dropped,
               (unsigned long long)ls.usb_bytes, (unsigned long long)ls.usb_skipped, ls.ram_rotations);
    }
    nbt::alog::stop(1500);   // last lines to RAM, USB copy fsync'd; bounded (SIGKILL comes 10 s after quit)
    fflush(stdout);
    // Leave without running static destructors: detached threads (DSI sender loops, wireless bring-up) may still
    // be running, and tearing globals down under them crashed at exit (nbt-aad-21: SIGSEGV after "shutdown complete").
    _exit(0);
}
