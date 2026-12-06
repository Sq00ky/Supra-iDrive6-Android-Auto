// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host simulation for the screen gate (issue #40: the controller also drives iDrive under the Android Auto picture).
//
// The iDrive app itself (rhmiapp/nbt_aad_app.cpp) is compiled into this file, with its libc calls redirected into a
// temp directory and onto a simulated clock, and runs against two models:
//   - iDrive: which screen is on top, when it takes a focus event from the app, the focus / visible notifications it
//     sends, what the driver does on the controller. The rule for focus events is a setting, because cars differ:
//       kStrict            taken while one of our states is on top, for 2 s after it left, and after the driver's own
//                          press of our entry / rows; refused from iDrive's own screens. This is what an F30 on
//                          NBTevo_Y24073J logged on 2026-11-05 (8 refusals after "Start automatically", taken from our
//                          menu, taken right after a hard key).
//       kMenuFromAnywhere  as kStrict, but event 53 (our menu) is taken from anywhere: the car PR #127 was tested on.
//       kLenient           always taken.
//       kNeverState        as kStrict, but event 52 is never taken (a unit that never shows state 13).
//   - nbt-aad: its main loop's screen decision around the real gate (src/screen_gate.hpp), the state file, the control
//     port messages.
// Every turn or push of the knob is counted by where it went: to the phone, to iDrive's blank state (does nothing), or
// to an iDrive screen. "blind" is a knob input that reached an iDrive screen while the picture was up - the bug.
//
// Each scenario runs in its own process (the app keeps its state in globals). Build and run:
//   make -C tests run-test_hold_gate_sim
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <new>
#include <sys/stat.h>
#include <spawn.h>
#include <sys/wait.h>
#include <dlfcn.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include <dirent.h>
#include <ftw.h>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "screen_gate.hpp"

// ---- what the app's libc calls are redirected to ---------------------------------------------------------------------
namespace sim {

uint64_t g_ms = 100000;                  // monotonic ms (never 0, so "| 1u" stamps and 0 = "never" both work)
const time_t kWallBase = 1800000000;     // a set clock: the bootloop guard treats an unset one (1980) differently

int xclock_gettime(clockid_t, struct timespec* ts) {
    ts->tv_sec = (time_t)(g_ms / 1000);
    ts->tv_nsec = (long)(g_ms % 1000) * 1000000L;
    return 0;
}
time_t xtime(time_t* t) {
    time_t v = kWallBase + (time_t)(g_ms / 1000);
    if (t) *t = v;
    return v;
}

// The car's paths live under a temp directory.
std::string g_root;
const std::string& root() {
    if (g_root.empty()) {
        const char* tmp = getenv("TMPDIR");
        std::string tmpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/nbt-hold-gate-sim.XXXXXX";
        std::vector<char> buf(tmpl.begin(), tmpl.end());
        buf.push_back(0);
        char* d = mkdtemp(&buf[0]);
        g_root = d ? d : "/tmp";
    }
    return g_root;
}
bool carPath(const char* p) {
    static const char* const kPrefixes[] = { "/dev/shmem", "/var/opt/aa", "/opt/aa", "/opt/hmi", "/opt/sys", "/etc/nbt_",
                                             "/tmp/", "/mnt" };
    if (!p) return false;
    for (size_t i = 0; i < sizeof(kPrefixes) / sizeof(kPrefixes[0]); ++i)
        if (strncmp(p, kPrefixes[i], strlen(kPrefixes[i])) == 0) return true;
    return false;
}
std::string rp(const char* p) { return carPath(p) ? root() + p : std::string(p ? p : ""); }
void mkparents(const std::string& path) {
    for (size_t i = root().size() + 1; i < path.size(); ++i)
        if (path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
}
FILE* xfopen(const char* p, const char* mode) {
    std::string r = rp(p);
    if (mode && mode[0] != 'r' && carPath(p)) mkparents(r);
    return fopen(r.c_str(), mode);
}
int xopen(const char* p, int flags, ...) {
    int mode = 0;
    if (flags & O_CREAT) {
        va_list ap;
        va_start(ap, flags);
        mode = va_arg(ap, int);
        va_end(ap);
    }
    std::string r = rp(p);
    if ((flags & O_CREAT) && carPath(p)) mkparents(r);
    return open(r.c_str(), flags, mode);
}
int xstat(const char* p, struct stat* st) { return stat(rp(p).c_str(), st); }
int xaccess(const char* p, int m) { return access(rp(p).c_str(), m); }
int xunlink(const char* p) { return unlink(rp(p).c_str()); }
int xmkdir(const char* p, mode_t m) {
    std::string r = rp(p);
    if (carPath(p)) mkparents(r);
    return mkdir(r.c_str(), m);
}
int xrename(const char* a, const char* b) { return rename(rp(a).c_str(), rp(b).c_str()); }

// The daemon model (below, after the app).
void daemonMessage(const char* msg, size_t n);
bool daemonAlive(int pid);
bool daemonIdentity(int pid, uint64_t& started);
void daemonSignal(int pid, int sig);
int daemonLaunch(const char* path, char* const argv[]);

ssize_t xsendto(int, const void* buf, size_t n, int, const struct sockaddr*, socklen_t) {
    daemonMessage(static_cast<const char*>(buf), n);
    return (ssize_t)n;
}
int xselect(int, fd_set*, fd_set*, fd_set*, struct timeval*) { return 0; }   // nothing answers on a real socket here
int xkill(pid_t pid, int sig) {
    if (sig == 0) {
        if (daemonAlive((int)pid)) return 0;
        errno = ESRCH;
        return -1;
    }
    daemonSignal((int)pid, sig);
    return 0;
}
int xposix_spawn(pid_t* pid, const char* path, const posix_spawn_file_actions_t*, const posix_spawnattr_t*,
                 char* const argv[], char* const[]) {
    int p = daemonLaunch(path, argv);
    if (pid) *pid = (pid_t)p;
    return p > 0 ? 0 : ENOENT;
}
pid_t xwaitpid(pid_t, int*, int) {
    errno = ECHILD;
    return -1;
}
void* xdlsym(void*, const char*) { return NULL; }   // no libCoreFramework: the app builds its Runnable vtables itself

} // namespace sim

#define fopen(p, m)          sim::xfopen((p), (m))
#define open(...)            sim::xopen(__VA_ARGS__)
#define stat(p, s)           sim::xstat((p), (s))
#define access(p, m)         sim::xaccess((p), (m))
#define unlink(p)            sim::xunlink((p))
#define mkdir(p, m)          sim::xmkdir((p), (m))
#define rename(a, b)         sim::xrename((a), (b))
#define sendto(...)          sim::xsendto(__VA_ARGS__)
#define select(...)          sim::xselect(__VA_ARGS__)
#define kill(p, s)           sim::xkill((p), (s))
#define posix_spawn(...)     sim::xposix_spawn(__VA_ARGS__)
#define waitpid(...)         sim::xwaitpid(__VA_ARGS__)
#define dlsym(h, n)          sim::xdlsym((h), (n))
#define clock_gettime(c, t)  sim::xclock_gettime((c), (t))
#define time(t)              sim::xtime((t))
// The app verifies the daemon through QNX procfs; here the simulated daemon answers for itself.
#define NBT_HOST_DAEMON_IDENTITY(pid, out) (sim::daemonIdentity((pid), (out).started) ? ((out).pid = (pid_t)(pid), true) : false)

#include "../rhmiapp/nbt_aad_app.cpp"

#undef fopen
#undef open
#undef stat
#undef access
#undef unlink
#undef mkdir
#undef rename
#undef sendto
#undef select
#undef kill
#undef posix_spawn
#undef waitpid
#undef dlsym
#undef clock_gettime
#undef time

// ---- iDrive -----------------------------------------------------------------------------------------------------------
namespace fw {
struct Posted { uint64_t due; void* runnable; };
std::vector<Posted> g_posted;
std::map<unsigned, bmw::ActionDelegate> g_actions;                          // raAction -> handler
std::map<std::pair<unsigned, unsigned>, bmw::ActionDelegate> g_notify;      // (hmiState, kind) -> handler
std::map<std::string, bmw::CdsDelegate> g_cds;                              // property -> handler
std::vector<std::pair<uint64_t, unsigned> > g_events;                       // focus events the app fired: (ms, id)
void* g_vtbl[2 + 40];
void fakeSlot(void*) {}
} // namespace fw

namespace hmi {

// iDrive contexts (ids from car logs; 1246 = the Bluetooth audio player with its control bar, F30 2026-11-05).
enum { kMain = 3, kMedia = 20, kCheckControl = 681, kCamera = 692, kPlayer = 1246, kCall = 1856 };
// How iDrive treats a focus event from our app (see the top of this file). kF30 is set up per scenario with the flags
// below: the hypotheses for "Android Auto does not come up from the media player" (user, 2026-11-13).
enum Policy { kLenient, kStrict, kMenuFromAnywhere, kNeverState, kF30 };
enum { kFocus = 1, kVisible = 11 };          // notification kinds, as the app registers them

Policy g_policy = kStrict;
int g_top = kMain;                 // 10 / 12 / 13 / 14 = our states, anything else = one of iDrive's own screens
int g_under = 0;                   // the screen under a screen the car opened (camera, call, warning), 0 = none
uint64_t g_ourLostMs = 0;          // when our states last left the top
uint64_t g_userActionMs = 0;       // when the driver last pressed our entry or one of our rows
uint64_t g_refuseUntilMs = 0;      // a popup or a burst of hard keys: every focus event is refused until then
uint32_t g_showDelayMs = 400;      // an accepted focus event shows its state this much later (0.3-1.0 s in car logs)
uint32_t g_graceMs = 2000;         // kStrict: how long after our state left the top a focus event is still taken
// kF30, from one of iDrive's own screens (from our states everything is taken, as with kStrict):
bool g_nativeMoves = false;        // events 50 / 51 (main menu, Media/Radio list) are taken
bool g_nativeState = false;        // event 900 (state 13 by its HMI id) is taken, when the id is the right one
bool g_playerBlocks = true;        // on the player, events 52 / 53 are refused; elsewhere 53 is taken, 52 is not
uint64_t g_playerBusyUntilMs = 0;  // on the player, everything is refused until then (an HMI still starting up)
uint64_t g_reassertUntilMs = 0;    // until then the player takes the screen back g_reassertDelayMs after it was left
uint32_t g_reassertDelayMs = 800;  //   for one of our states (the car switching to its Bluetooth source)
int g_reasserts = 0;
int g_state13Ctx = 50002;          // state 13's HMI state id on this unit
int g_model901 = 50002;            // what model 901 (event 900's target) holds: NbtAad.xml's value, or the app's update
struct Pending { uint64_t due; int target; };
std::vector<Pending> g_pending;
int g_taken = 0, g_refused = 0;
int g_focusIndex = 0;              // moves with the driver's knob on iDrive's own screens

bool ours(int s) { return s == 10 || s == 12 || s == 13 || s == 14; }

// What hmi.graphicalContext reports for a screen. Our states: 50000 + their order in NbtAad.xml (10, 12, 13, 11, 14).
void describe(int s, int& vc, const char*& widget, const char*& title) {
    title = "";
    switch (s) {
    case 10: vc = g_state13Ctx - 2; widget = "LT_Button_A4A"; title = "Android Auto"; return;
    case 12: vc = g_state13Ctx - 1; widget = "LT_List"; title = "About"; return;
    case 13: vc = g_state13Ctx; widget = "GFXIDENTIFIER_INVALID"; title = "Android Auto"; return;
    case 14: vc = g_state13Ctx + 2; widget = "LT_CheckBox_1Row"; title = "Settings"; return;
    case kMain: vc = kMain; widget = "LT_Table_ID6L_Pad_Title"; return;
    case kMedia: vc = kMedia; widget = "LT_Button_1Row_1CheckLeft_1IconLeft"; title = "Media/Radio"; return;
    case kPlayer: vc = kPlayer; widget = "LT_Button_Controlbar"; return;
    case kCheckControl: vc = kCheckControl; widget = "LT_ScrollLabel_CCM_Details"; return;
    case kCamera: vc = kCamera; widget = "TopViewCamera"; return;
    case kCall: vc = kCall; widget = "LT_Button_1Row"; title = "Phone"; return;
    default: vc = s; widget = "LT_Button_1Row"; return;
    }
}

void publishContext() {
    std::map<std::string, bmw::CdsDelegate>::iterator it = fw::g_cds.find("hmi.graphicalContext");
    if (it == fw::g_cds.end()) return;               // the app subscribes 1.5 s after its onInit
    int vc = 0;
    const char* widget = "";
    const char* title = "";
    describe(g_top, vc, widget, title);
    char json[256];
    snprintf(json, sizeof(json), "{\"graphicalContext\":{\"visibleContext\":%d,\"focusIndex\":%d,\"listIndex\":-1,"
             "\"widgetType\":\"%s\",\"menuTitle\":\"%s\"}}", vc, g_focusIndex, widget, title);
    std::vector<unsigned short> w;
    for (const char* q = json; *q; ++q) w.push_back((unsigned short)(unsigned char)*q);
    w.push_back(0);
    bmw::BasicString<unsigned short> str(&w[0]);
    it->second.stub(it->second.object, str);
}

void notify(unsigned state, unsigned kind, bool v) {
    std::map<std::pair<unsigned, unsigned>, bmw::ActionDelegate>::iterator it = fw::g_notify.find(std::make_pair(state, kind));
    if (it == fw::g_notify.end()) return;
    bmw::Parcel p(v);
    it->second.stub(it->second.object, p);
}

// Notification order as in the car logs: hmi.graphicalContext first (F30: ~1 s before the focus notification), then
// 10 -> 13 is "menu focus 0, 13 visible 1, 13 focus 1"; BACK from 13 is "13 focus 0, 13 visible 0, menu focus 1".
void setTop(int s) {
    if (s == g_top) return;
    const int old = g_top;
    g_top = s;
    g_focusIndex = 0;
    if (ours(old) && !ours(s)) g_ourLostMs = sim::g_ms;
    publishContext();
    if (old == 13) { notify(13, kFocus, false); notify(13, kVisible, false); }
    else if (old == 10 || old == 14) notify((unsigned)old, kFocus, false);
    if (s == 13) { notify(13, kVisible, true); notify(13, kFocus, true); }
    else if (s == 10 || s == 14) notify((unsigned)s, kFocus, true);
    // The player takes the screen back after one of our states took it from the player (kF30 re-assert).
    if (old == kPlayer && ours(s) && sim::g_ms < g_reassertUntilMs) {
        Pending p = { sim::g_ms + g_reassertDelayMs, -kPlayer };
        g_pending.push_back(p);
    }
}

bool f30Accepts(unsigned id, bool fromOurs) {
    if (fromOurs) return true;
    const bool player = g_top == kPlayer;
    if (player && sim::g_ms < g_playerBusyUntilMs) return false;
    if (id == 900) return g_nativeState;
    if (id == 50 || id == 51) return g_nativeMoves;
    if (player) return !g_playerBlocks;
    return id == 53;
}

// The app fired a focus event: 52 = our blank state 13, 53 = our menu 10, 50 = iDrive's main menu, 51 = Media/Radio,
// 900 = the native state held by model 901.
void onEvent(unsigned id) {
    const uint64_t now = sim::g_ms;
    const bool onTop = ours(g_top);
    const bool recent = g_ourLostMs && now - g_ourLostMs <= g_graceMs;
    const bool user = g_userActionMs && now - g_userActionMs <= 3000;
    bool ok = false;
    switch (g_policy) {
    case kLenient: ok = true; break;
    case kStrict: ok = onTop || recent || user; break;
    case kMenuFromAnywhere: ok = onTop || recent || user || id == 53; break;
    case kNeverState: ok = id != 52 && id != 900 && (onTop || recent || user); break;
    case kF30: ok = f30Accepts(id, onTop || recent || user); break;
    }
    if (now < g_refuseUntilMs) ok = false;
    // "Only accepted while our screen is on top" (upstream readme), except where a kF30 scenario takes native moves.
    if ((id == 50 || id == 51) && !onTop && !(g_policy == kF30 && g_nativeMoves)) ok = false;
    int target = id == 52 ? 13 : id == 53 ? 10 : id == 50 ? (int)kMain : id == 51 ? (int)kMedia : 0;
    if (id == 900) target = g_model901 == g_state13Ctx ? 13 : 0;    // another unit's numbering: no such state here
    if (!ok || !target) { ++g_refused; return; }
    ++g_taken;
    Pending p = { now + g_showDelayMs, target };
    g_pending.push_back(p);
}

void tick() {
    for (size_t i = 0; i < g_pending.size();) {
        if (g_pending[i].due <= sim::g_ms) {
            const int target = g_pending[i].target;
            g_pending.erase(g_pending.begin() + (long)i);
            if (target < 0) {                            // the player takes the screen back by itself
                if (ours(g_top)) { ++g_reasserts; setTop(-target); }
            } else {
                g_under = 0;
                setTop(target);
            }
            i = 0;
        } else {
            ++i;
        }
    }
}

// The car opens a screen of its own over the current one (camera, call screen, a warning) and closes it again.
void carOpens(int ctx) { g_under = g_top; setTop(ctx); }
void carCloses() { if (g_under) { const int u = g_under; g_under = 0; setTop(u); } }

} // namespace hmi

// ---- the app framework (libAppFramework / libCoreFramework stand-ins for what the app declares) ----------------------
namespace bmw {
template <typename T> BasicString<T>::BasicString(const T* s) {
    size_t n = 0;
    while (s[n]) ++n;
    m_data = static_cast<T*>(malloc((n + 1) * sizeof(T)));
    memcpy(m_data, s, (n + 1) * sizeof(T));
}
template <typename T> BasicString<T>::BasicString(const BasicString& o) {
    size_t n = 0;
    while (o.m_data[n]) ++n;
    m_data = static_cast<T*>(malloc((n + 1) * sizeof(T)));
    memcpy(m_data, o.m_data, (n + 1) * sizeof(T));
}
template <typename T> BasicString<T>::~BasicString() { free(m_data); }

Parcel::Parcel(bool value) { memset(m_storage, 0, sizeof(m_storage)); m_storage[0] = value ? 1 : 0; }
Parcel::~Parcel() {}
void Parcel::readBool(bool& value) const { value = m_storage[0] != 0; }
TextID::TextID(unsigned id) : m_id(id), m_type(0x28) { (void)m_id; (void)m_type; }
ImageID::ImageID(unsigned id) : m_id(id), m_type(0x2b) { (void)m_id; (void)m_type; }
Variant::~Variant() { delete m_obj; }
template <typename K, typename V> Map<K, V>::~Map() {}
template <typename K, typename V> V& Map<K, V>::operator[](const K&) { static V v; return v; }
DataTableBase::DataTableBase(Map<unsigned, Variant>*, unsigned) { memset(m_storage, 0, sizeof(m_storage)); }

PluginApp::PluginApp(IDispatcher&, BasicString<char>, unsigned, unsigned, RHMIInterfaceVersion, const Bundle&, const Bundle&) {
    memset(m_storage, 0, sizeof(m_storage));
    for (size_t i = 0; i < sizeof(fw::g_vtbl) / sizeof(fw::g_vtbl[0]); ++i) fw::g_vtbl[i] = reinterpret_cast<void*>(&fw::fakeSlot);
    *reinterpret_cast<void***>(this) = fw::g_vtbl + 2;   // the app copies this vtable and replaces three slots
}
void PluginApp::addHandler(unsigned actionId, const ActionDelegate& h) { fw::g_actions[actionId] = h; }
void PluginApp::addHandler(unsigned id, unsigned type, const ActionDelegate& h) { fw::g_notify[std::make_pair(id, type)] = h; }
void PluginApp::triggerEvent(unsigned eventId) {
    fw::g_events.push_back(std::make_pair(sim::g_ms, eventId));
    hmi::onEvent(eventId);
}
void PluginApp::post(Runnable* r, unsigned delayMs) {
    fw::Posted p = { sim::g_ms + delayMs, r };
    fw::g_posted.push_back(p);
}
void PluginApp::updateModel(unsigned, const TextID&) {}
void PluginApp::updateModel(unsigned, const ImageID&) {}
void PluginApp::updateModel(unsigned, bool) {}
void PluginApp::updateModel(unsigned, const BasicString<char>&) {}
void PluginApp::updateModel(unsigned id, int value) { if (id == 901) hmi::g_model901 = value; }
void PluginApp::updateModel(unsigned, const DataTableBase&) {}
void PluginApp::setProperty(unsigned, unsigned, const Parcel&) {}
void PluginApp::cdsAddPropertyChangedEventHandler(BasicString<char>& prop, unsigned, const CdsDelegate& h) { fw::g_cds[prop.raw()] = h; }
bool PluginApp::onInit() { return true; }
void PluginApp::onFinalize() {}
} // namespace bmw

// ---- nbt-aad ----------------------------------------------------------------------------------------------------------
namespace dmn {

bool g_running = false;
int g_pid = 0, g_nextPid = 4242;
bool g_fourFields = true;          // a daemon with the gate: writes the want field (7th) and gates; false = without it
bool g_act = false;                // a phone session is up
bool g_userExit = false;           // the driver left Android Auto (exit icon, BACK hold, "hide")
bool g_reverse = false;
bool g_shown = false;              // the picture is up, the knob goes to the phone
int g_hold = -1;                   // the iDrive app's last "hold <n>"
uint64_t g_keyMs = 0;              // a hard key went to the phone (overlay 3 for 3 s)
uint64_t g_lastTick = 0;
nbt::screengate::Gate g_gate;
int g_shows = 0, g_hides = 0;
uint64_t g_shownAt = 0, g_hiddenAt = 0;
int g_holdMsgs = 0;

std::string stateFile() { return sim::root() + "/dev/shmem/nbt-aad-state"; }

void write() {
    if (!g_running) return;
    const bool want = g_act && !g_userExit && !g_reverse;
    const int ov = g_shown ? ((g_keyMs && sim::g_ms - g_keyMs < 3000) ? 3 : 1) : 0;
    char rec[64];
    int n = g_fourFields
                ? snprintf(rec, sizeof(rec), "%-11.11s %10d %d 0 0 0 %d\n", g_act ? "connected" : "idle", g_pid, ov, want ? 1 : 0)
                : snprintf(rec, sizeof(rec), "%-11.11s %10d %d 0 0 0\n", g_act ? "connected" : "idle", g_pid, ov);
    sim::mkparents(stateFile());
    FILE* f = fopen(stateFile().c_str(), "w");
    if (f) { fwrite(rec, 1, (size_t)n, f); fclose(f); }
}

// The main loop's screen decision (src/main.cpp): want, then the gate, then the picture and the knob follow.
void tick() {
    if (!g_running) return;
    const bool want = g_act && !g_userExit && !g_reverse;
    const bool show = g_fourFields ? g_gate.allow(want, g_shown, g_hold, (uint32_t)sim::g_ms) : want;
    if (show != g_shown) {
        g_shown = show;
        if (show) { ++g_shows; g_shownAt = sim::g_ms; }
        else { ++g_hides; g_hiddenAt = sim::g_ms; }
    }
    write();
}

void stop() {
    g_running = false;
    g_shown = false;
    unlink(stateFile().c_str());
}

} // namespace dmn

namespace sim {
void daemonMessage(const char* msg, size_t n) {
    if (!dmn::g_running) return;
    std::string m(msg, n);
    if (m.compare(0, 5, "hold ") == 0) {
        ++dmn::g_holdMsgs;
        if (!dmn::g_fourFields) return;                  // an older daemon: "unknown request"
        dmn::g_hold = atoi(m.c_str() + 5);
        dmn::tick();                                     // g_mainWake: acted on at once
    } else if (m.compare(0, 4, "show") == 0) {
        dmn::g_userExit = false;
    } else if (m.compare(0, 4, "hide") == 0) {
        dmn::g_userExit = true;
    } else if (m.compare(0, 5, "gear ") == 0) {
        dmn::g_reverse = atoi(m.c_str() + 5) == 2;
    } else if (m.compare(0, 4, "quit") == 0) {
        dmn::stop();
    }
}
bool daemonAlive(int pid) { return dmn::g_running && pid == dmn::g_pid; }
bool daemonIdentity(int pid, uint64_t& started) {
    if (!daemonAlive(pid)) return false;
    started = 1000u + (uint64_t)pid;                     // one start time per simulated daemon run
    return true;
}
void daemonSignal(int pid, int) { if (daemonAlive(pid)) dmn::stop(); }
int daemonLaunch(const char* path, char* const argv[]) {
    const char* base = path ? strrchr(path, '/') : NULL;
    if (!base || strcmp(base + 1, "nbt-aad") != 0 || (argv && argv[0] && argv[1])) return 9000;   // LayerManagerControl, pf_aa
    dmn::g_running = true;
    dmn::g_pid = dmn::g_nextPid++;
    dmn::g_act = dmn::g_userExit = dmn::g_reverse = dmn::g_shown = false;
    dmn::g_hold = -1;
    dmn::write();
    return dmn::g_pid;
}
} // namespace sim

// ---- the driver, the clock, the checks ---------------------------------------------------------------------------------
namespace t {

struct Inputs {
    int phone;       // reached the phone (the picture was up)
    int inert;       // reached iDrive's blank state 13: does nothing
    int idrive;      // drove an iDrive screen the driver could see (no picture up)
    int blind;       // drove an iDrive screen under the picture: the bug
    int blindMenu;   // drove our own menu under the picture
} g_in = { 0, 0, 0, 0, 0 };
int g_fail = 0;

void runPosted() {
    for (size_t i = 0; i < fw::g_posted.size();) {
        if (fw::g_posted[i].due <= sim::g_ms) {
            void* r = fw::g_posted[i].runnable;
            fw::g_posted.erase(fw::g_posted.begin() + (long)i);
            (reinterpret_cast<void (*)(void*)>((*reinterpret_cast<void***>(r))[2]))(r);   // Runnable::run
            i = 0;
        } else {
            ++i;
        }
    }
}

void advance(uint32_t ms) {
    for (uint32_t done = 0; done < ms; done += 10) {
        sim::g_ms += 10;
        hmi::tick();
        if (sim::g_ms - dmn::g_lastTick >= 250) { dmn::g_lastTick = sim::g_ms; dmn::tick(); }
        runPosted();
    }
}

double nowS() { return (double)(sim::g_ms - 100000) / 1000.0; }

void check(bool ok, const char* fmt, ...) {
    char what[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(what, sizeof(what), fmt, ap);
    va_end(ap);
    printf("  %s [%6.1f s] %s\n", ok ? "ok  " : "FAIL", nowS(), what);
    if (!ok) ++g_fail;
}

// One turn or push of the knob: the phone gets it while the picture is up, and iDrive always gets its copy.
void knob() {
    if (dmn::g_shown) ++g_in.phone;
    if (hmi::g_top == 13) ++g_in.inert;
    else if (!dmn::g_shown) { ++g_in.idrive; ++hmi::g_focusIndex; hmi::publishContext(); }   // the driver uses iDrive
    else if (hmi::ours(hmi::g_top)) ++g_in.blindMenu;
    else ++g_in.blind;
}
void knobFor(uint32_t ms, uint32_t every = 500) {
    for (uint32_t done = 0; done < ms; done += every) { advance(every); knob(); }
}

void pressRow(unsigned raAction) {
    hmi::g_userActionMs = sim::g_ms;
    std::map<unsigned, bmw::ActionDelegate>::iterator it = fw::g_actions.find(raAction);
    if (it == fw::g_actions.end()) { check(false, "no handler for raAction %u", raAction); return; }
    bmw::Parcel p(true);
    it->second.stub(it->second.object, p);
}
// The Open Android Auto entry stored on a favourite key: one press, from any iDrive screen.
void favouriteKey() { pressRow(2); }
// Media/Radio > Android Auto: iDrive's own navigation into our menu.
void opensEntry() { hmi::g_userActionMs = sim::g_ms; hmi::setTop(10); }
// "Start Android Auto" / "Open Android Auto", the first row of our menu.
void pressStartRow() { if (hmi::g_top == 10) pressRow(21); else check(false, "Start row pressed, but our menu is not on top"); }
// MENU: the phone gets it while the picture is up (Android Auto's launcher), and iDrive goes to its main menu.
void hardKey() {
    if (dmn::g_shown) dmn::g_keyMs = sim::g_ms;
    hmi::g_under = 0;
    hmi::setTop(hmi::kMain);
}
// BACK, short: the phone gets it while the picture is up, and iDrive pops one state.
void backKey() {
    if (dmn::g_shown) dmn::g_keyMs = sim::g_ms;
    if (hmi::g_top == 13 || hmi::g_top == 14 || hmi::g_top == 12) hmi::setTop(10);
    else if (hmi::g_top == 10) hmi::setTop(hmi::kMedia);
}
void cds(const char* prop, const char* json) {
    std::map<std::string, bmw::CdsDelegate>::iterator it = fw::g_cds.find(prop);
    if (it == fw::g_cds.end()) { check(false, "no CDS handler for %s", prop); return; }
    std::vector<unsigned short> w;
    for (const char* p = json; *p; ++p) w.push_back((unsigned short)(unsigned char)*p);
    w.push_back(0);
    bmw::BasicString<unsigned short> s(&w[0]);
    it->second.stub(it->second.object, s);
}

size_t eventsSince(uint64_t ms, unsigned id = 0) {
    size_t n = 0;
    for (size_t i = 0; i < fw::g_events.size(); ++i)
        if (fw::g_events[i].first >= ms && (!id || fw::g_events[i].second == id)) ++n;
    return n;
}

void touch(const std::string& path) {
    sim::mkparents(path);
    FILE* f = fopen(path.c_str(), "w");
    if (f) { fputs("1\n", f); fclose(f); }
}

// The head unit boots: iDrive on its main menu, the app loaded and initialised.
void boot(hmi::Policy policy, bool startAutomatically, bool newDaemon = true) {
    hmi::g_policy = policy;
    dmn::g_fourFields = newDaemon;
    touch(sim::root() + "/opt/aa/nbt-aad");
    if (startAutomatically) touch(sim::root() + "/var/opt/aa/autostart");
    static char dummy[64];
    bmw::PluginApp* app = createApp(*reinterpret_cast<bmw::IDispatcher*>(dummy), "NbtAad",
                                    *reinterpret_cast<bmw::Bundle*>(dummy), *reinterpret_cast<bmw::Bundle*>(dummy));
    if (!app) { check(false, "createApp returned NULL"); exit(1); }
    appOnInit(app);
}

// Start automatically, nbt-aad up, then the phone connects by itself (iDrive on its main menu, untouched).
uint64_t bootAndConnect(hmi::Policy policy, bool newDaemon = true) {
    boot(policy, true, newDaemon);
    advance(19000);
    hmi::publishContext();                               // what iDrive shows; the app has subscribed by now
    check(dmn::g_running, "nbt-aad started by \"Start automatically\"");
    advance(11000);
    dmn::g_act = true;
    return sim::g_ms;
}

// The usual way in on a strict unit: the driver opens the Android Auto entry while the phone is connected.
void connectAndEnter(hmi::Policy policy) {
    bootAndConnect(policy);
    advance(15000);
    opensEntry();
    advance(3000);
    check(dmn::g_shown && hmi::g_top == 13, "set-up: Android Auto on screen, iDrive on the blank state");
}

// ---- scenarios --------------------------------------------------------------------------------------------------------

// The reported bug. Start automatically, the phone connects by itself, iDrive refuses the blank state from its own
// screens. Before: the picture came up anyway and every knob input also drove the iDrive main menu under it.
void f30StartAutomatically() {
    const uint64_t connected = bootAndConnect(hmi::kStrict);
    knobFor(40000, 700);
    check(dmn::g_shows == 0, "the picture stayed down while iDrive was not on the blank state");
    check(g_in.blind == 0 && g_in.blindMenu == 0, "no knob input reached iDrive under a picture (blind %d)", g_in.blind);
    check(g_in.idrive >= 50 && g_in.phone == 0, "the knob drove the iDrive the driver sees (%d inputs)", g_in.idrive);
    check(hmi::g_top == hmi::kMain, "iDrive stayed on the screen the driver was on");
    const size_t fired = eventsSince(connected);
    check(fired >= 5 && fired <= 10, "40 s, the driver turning the knob: %u requests, none while the screen moves",
          (unsigned)fired);
    check(eventsSince(connected, 53) >= 1 && eventsSince(connected, 900) >= 1, "through our menu (53) and natively (900)");
    advance(600000);                                     // ten minutes, nobody touches anything
    const size_t all = eventsSince(connected);
    check(all <= 16, "ten minutes later: %u requests in all, then it stopped", (unsigned)all);
    advance(300000);
    check(eventsSince(connected) == all, "no further focus events in the next five minutes");
    check(dmn::g_shows == 0, "still down");
    // One press of the favourite key ("Open Android Auto").
    const uint64_t pressed = sim::g_ms;
    favouriteKey();
    advance(3000);
    check(dmn::g_shown && hmi::g_top == 13, "favourite key: iDrive on the blank state and the picture up");
    check(dmn::g_shownAt - pressed <= 2000, "within %u ms of the press", (unsigned)(dmn::g_shownAt - pressed));
    const Inputs before = g_in;
    knobFor(10000);
    check(g_in.phone - before.phone == 20 && g_in.inert - before.inert == 20, "20 knob inputs: all to the phone, none acted on in iDrive");
    check(g_in.blind == 0 && g_in.blindMenu == 0, "no blind input");
}

// Same start, and the driver opens Media/Radio > Android Auto instead: the entry opens Android Auto in one press.
void f30EntryOpensAndroidAuto() {
    bootAndConnect(hmi::kStrict);
    knobFor(20000);
    check(dmn::g_shows == 0 && g_in.blind == 0, "waiting behind iDrive, nothing blind");
    const uint64_t opened = sim::g_ms;
    opensEntry();
    advance(3000);
    check(dmn::g_shown && hmi::g_top == 13, "the Android Auto entry: blank state and picture");
    check(dmn::g_shownAt - opened <= 1500, "within %u ms", (unsigned)(dmn::g_shownAt - opened));
    knobFor(5000);
    check(g_in.blind == 0 && g_in.blindMenu == 0, "no blind input");
}

// A car that takes the state from anywhere: the picture still comes up by itself, a moment later than before.
void lenientCarComesUpByItself() {
    const uint64_t connected = bootAndConnect(hmi::kLenient);
    advance(4000);
    check(dmn::g_shown && hmi::g_top == 13, "picture up by itself, iDrive on the blank state");
    check(dmn::g_shownAt - connected <= 2500, "%u ms after the phone connected", (unsigned)(dmn::g_shownAt - connected));
    knobFor(10000);
    check(g_in.blind == 0 && g_in.blindMenu == 0 && g_in.phone == 20, "20 knob inputs to the phone, none blind");
}

// The car PR #127 was tested on: the state is refused from iDrive's screens, our menu is not. The ladder's second step.
void menuFromAnywhereComesUpByItself() {
    const uint64_t connected = bootAndConnect(hmi::kMenuFromAnywhere);
    advance(6000);
    check(dmn::g_shown && hmi::g_top == 13, "picture up by itself through our menu");
    check(dmn::g_shownAt - connected <= 4500, "%u ms after the phone connected", (unsigned)(dmn::g_shownAt - connected));
    check(eventsSince(connected, 53) == 1, "one event 53");
    knobFor(5000);
    check(g_in.blind == 0 && g_in.blindMenu == 0, "no blind input");
}

// The phone's link drops and comes back (wireless): iDrive stays on the blank state, so the picture returns with the
// knob already held and no focus event is needed.
void reconnectFindsTheHold() {
    connectAndEnter(hmi::kStrict);
    dmn::g_act = false;                                  // "No data from phone"
    advance(1500);
    check(!dmn::g_shown, "link lost: the picture is down");
    check(hmi::g_top == 13, "iDrive stays on the blank state for the reconnect");
    const uint64_t lost = sim::g_ms;
    knobFor(9000);
    check(hmi::g_top == 13, "still there 10 s later");
    dmn::g_act = true;
    const uint64_t back = sim::g_ms;
    advance(600);
    check(dmn::g_shown, "reconnected: the picture is back");
    check(dmn::g_shownAt - back <= 300, "%u ms after the session came up", (unsigned)(dmn::g_shownAt - back));
    check(eventsSince(lost) == 0, "without a single focus event");
    knobFor(5000);
    check(g_in.blind == 0 && g_in.blindMenu == 0, "no blind input");
}

// The phone does not come back: after NBT_AA_RECONNECT_HOLD_S (30) iDrive goes to its main menu. A phone that connects
// later is then a background connection again: it waits for the entry on a strict unit.
void noReconnectGoesHome() {
    connectAndEnter(hmi::kStrict);
    dmn::g_act = false;
    advance(28000);
    check(hmi::g_top == 13, "28 s after the link ended: still on the blank state");
    advance(5000);
    check(hmi::g_top == hmi::kMain, "33 s: iDrive is on its main menu");
    advance(30000);
    dmn::g_act = true;
    knobFor(20000);
    check(dmn::g_shows == 1, "a phone that connects a minute later waits behind iDrive");
    check(g_in.blind == 0, "no blind input");
    favouriteKey();
    advance(3000);
    check(dmn::g_shown && hmi::g_top == 13, "the favourite key brings it up");
}

// The driver leaves the blank state while the phone is away: iDrive is theirs, nothing pulls it back.
void driverLeavesDuringReconnectWait() {
    connectAndEnter(hmi::kStrict);
    dmn::g_act = false;
    advance(3000);
    hardKey();                                           // MENU
    advance(40000);
    check(hmi::g_top == hmi::kMain, "MENU during the wait: iDrive stays on its main menu");
    check(eventsSince(sim::g_ms - 40000) == 0, "no focus event while no phone is connected");
}

// MENU with the picture up: the phone gets it, iDrive leaves the blank state and is put back within the grace. The
// picture never goes down.
void hardKeyKeepsThePicture() {
    connectAndEnter(hmi::kStrict);
    const int hides = dmn::g_hides;
    hardKey();
    advance(3000);
    check(dmn::g_hides == hides && dmn::g_shown, "the picture stayed up");
    check(hmi::g_top == 13, "iDrive is back on the blank state");
    backKey();                                           // BACK pops iDrive to our menu
    advance(2000);
    check(dmn::g_hides == hides && dmn::g_shown && hmi::g_top == 13, "BACK: same, through our menu");
    knobFor(5000);
    check(g_in.blind == 0 && g_in.blindMenu == 0, "no blind input");
}

// iDrive keeps refusing after a hard key (a popup, a burst of keys) on a car that otherwise takes the state: the picture
// steps aside after the grace instead of staying up over an iDrive that has the knob, and comes back by itself.
void refusalStepsAsideAndComesBack() {
    bootAndConnect(hmi::kLenient);
    advance(4000);
    check(dmn::g_shown && hmi::g_top == 13, "set-up: on screen, held");
    const uint64_t left = sim::g_ms;
    hmi::g_refuseUntilMs = sim::g_ms + 12000;
    hardKey();
    advance(4000);
    check(dmn::g_shown, "4.0 s off the state: still inside the grace");
    advance(800);
    check(!dmn::g_shown, "4.8 s: stepped aside (iDrive visible, the knob drives what the driver sees)");
    knobFor(5000);
    check(g_in.blind == 0, "knob inputs meanwhile are not blind");
    advance(12000);
    check(dmn::g_shown && hmi::g_top == 13, "the refusal is over: blank state and picture are back by themselves");
    check(eventsSince(left) <= 8, "%u focus events in all", (unsigned)eventsSince(left));
}

// A screen the car opens over Android Auto with no driver input (Check Control): Android Auto steps aside for it, as
// before (NBT_AA_CAR_ASIDE), and nothing asks iDrive to leave the warning.
void carScreenStepsAside() {
    connectAndEnter(hmi::kStrict);
    const uint64_t opened = sim::g_ms;
    hmi::carOpens(hmi::kCheckControl);
    advance(5000);
    check(!dmn::g_shown, "the picture is down for the warning");
    check(hmi::g_top == hmi::kCheckControl, "the warning is on screen");
    check(dmn::g_userExit, "it stays aside until the Android Auto entry is used (as before)");
    check(eventsSince(opened + 2500) == 0, "nothing pulls iDrive off the warning");
}

// A phone call with the picture up: iDrive shows its call screen, Android Auto the call, and the picture stays.
void callKeepsThePicture() {
    connectAndEnter(hmi::kStrict);
    const int hides = dmn::g_hides;
    cds("communication.callStatus0", "{\"callStatus\":{\"id\":0,\"state\":3}}");
    hmi::carOpens(hmi::kCall);
    advance(20000);
    check(dmn::g_hides == hides && dmn::g_shown, "20 s into the call: the picture is still up");
    cds("communication.callStatus0", "{\"callStatus\":{\"id\":0,\"state\":0}}");
    hmi::carCloses();
    advance(3000);
    check(dmn::g_hides == hides && dmn::g_shown && hmi::g_top == 13, "call over: blank state back, picture never left");
}

// A call that comes while Android Auto waits behind iDrive does not bring the picture up.
void callDoesNotBringThePictureUp() {
    bootAndConnect(hmi::kStrict);
    advance(15000);
    cds("communication.callStatus0", "{\"callStatus\":{\"id\":0,\"state\":3}}");
    hmi::carOpens(hmi::kCall);
    advance(10000);
    check(dmn::g_shows == 0, "no picture during the call");
    cds("communication.callStatus0", "{\"callStatus\":{\"id\":0,\"state\":0}}");
    hmi::carCloses();
    advance(5000);
    check(dmn::g_shows == 0, "none after it");
}

// Reverse: the daemon takes the picture down for the camera, and it is back as soon as iDrive returns to the state.
void reverseAndBack() {
    connectAndEnter(hmi::kStrict);
    cds("driving.gear", "{\"gear\":2}");
    hmi::carOpens(hmi::kCamera);
    advance(8000);
    check(!dmn::g_shown, "reverse: the picture is down");
    const uint64_t out = sim::g_ms;
    cds("driving.gear", "{\"gear\":1}");
    hmi::carCloses();
    advance(1500);
    check(dmn::g_shown && hmi::g_top == 13, "out of reverse: picture back, iDrive on the blank state");
    check(dmn::g_shownAt - out <= 600, "%u ms after leaving reverse", (unsigned)(dmn::g_shownAt - out));
}

// The driver leaves Android Auto (the phone's exit icon): iDrive goes to its main menu at once, as before.
void driverExit() {
    connectAndEnter(hmi::kStrict);
    dmn::g_userExit = true;
    advance(2000);
    check(!dmn::g_shown && hmi::g_top == hmi::kMain, "exit icon: picture down, iDrive on its main menu");
    advance(60000);
    check(eventsSince(sim::g_ms - 59000) == 0, "and it is left alone");
}

// A unit that never takes state 13. The driver starts Android Auto from our menu and waits there: after 6 s it is shown
// anyway, as it was before the gate. A phone that connects in the background still waits.
void unitThatNeverTakesTheState() {
    boot(hmi::kNeverState, false);
    advance(10000);
    opensEntry();
    advance(1000);
    pressStartRow();                                     // "Start Android Auto": launches nbt-aad
    advance(3000);
    check(dmn::g_running, "nbt-aad started from the menu");
    advance(10000);
    dmn::g_act = true;
    const uint64_t connected = sim::g_ms;
    advance(5000);
    check(!dmn::g_shown, "5 s after connecting: still asking for the state");
    advance(3500);
    check(dmn::g_shown, "8.5 s: shown anyway, the driver is waiting for it in our menu");
    check(dmn::g_hold == 2, "the app reported hold 2");
    check(eventsSince(connected) <= 9, "%u focus events", (unsigned)eventsSince(connected));
}

// An older daemon (three-field state file, no gate) with the new app: as before, plus the ladder; the favourite key
// now gets the hold while the picture is up.
void olderDaemon() {
    bootAndConnect(hmi::kStrict, false);
    advance(1000);
    check(dmn::g_shown, "the picture comes up at once (no gate in this daemon)");
    advance(40000);
    check(dmn::g_holdMsgs == 0, "the app sends it no \"hold\" messages");
    check(hmi::g_top == hmi::kMain, "iDrive refused the state: still on its main menu");
    favouriteKey();
    advance(3000);
    check(hmi::g_top == 13, "favourite key with the picture up: iDrive on the blank state");
    const Inputs before = g_in;
    knobFor(5000);
    check(g_in.blind == before.blind, "no blind input from then on");
}

// ---- iDrive starts on its media player (user, 2026-11-13: "it often starts on the player, and from there Android Auto
// does not come up"). Each hypothesis for what the player refuses; in each, Android Auto must come up by itself, and no
// knob input may reach iDrive under the picture.
uint64_t bootOnPlayerAndConnect() {
    hmi::g_top = hmi::kPlayer;                           // the HMI starts on the player
    return bootAndConnect(hmi::kF30);
}

// The player refuses 52 / 53, but takes state 13 by its HMI id (event 900, a NativeStateID focus).
void playerTakesNativeState() {
    hmi::g_nativeState = true;
    const uint64_t connected = bootOnPlayerAndConnect();
    advance(8000);
    check(dmn::g_shown && hmi::g_top == 13, "up by itself from the player");
    check(dmn::g_shownAt - connected <= 7000, "%u ms after the phone connected", (unsigned)(dmn::g_shownAt - connected));
    check(eventsSince(connected, 900) == 1, "through event 900");
    knobFor(5000);
    check(g_in.blind == 0 && g_in.blindMenu == 0, "no blind input");
}

// The player refuses every request for one of our states, but takes the move to the Media/Radio list (event 51), where
// our menu is then taken.
void playerTakesNativeMoves() {
    hmi::g_nativeMoves = true;
    const uint64_t connected = bootOnPlayerAndConnect();
    advance(12000);
    check(dmn::g_shown && hmi::g_top == 13, "up by itself, through the Media/Radio list");
    check(dmn::g_shownAt - connected <= 11000, "%u ms after the phone connected", (unsigned)(dmn::g_shownAt - connected));
    check(eventsSince(connected, 51) == 1 && eventsSince(connected, 50) == 0, "one move (event 51), not the main menu");
    knobFor(5000);
    check(g_in.blind == 0 && g_in.blindMenu == 0, "no blind input");
}

// The player refuses everything. The driver leaves it (MENU): from the main menu our menu is taken.
void playerRefusesAllDriverLeaves() {
    const uint64_t connected = bootOnPlayerAndConnect();
    advance(61000);
    check(dmn::g_shows == 0 && hmi::g_top == hmi::kPlayer, "a minute on the player: Android Auto waits behind it");
    check(eventsSince(connected) <= 12, "%u requests meanwhile", (unsigned)eventsSince(connected));
    const uint64_t left = sim::g_ms;
    hardKey();                                           // MENU: iDrive's main menu
    advance(8000);
    check(dmn::g_shown && hmi::g_top == 13, "the driver left the player: Android Auto comes up");
    check(dmn::g_shownAt - left <= 7500, "%u ms after MENU (once the main menu stood still)",
          (unsigned)(dmn::g_shownAt - left));
    knobFor(5000);
    check(g_in.blind == 0 && g_in.blindMenu == 0, "no blind input");
}

// The HMI is still starting up: the player refuses everything for 90 s after the boot, then takes our menu.
void playerBusyAtBoot() {
    hmi::g_playerBusyUntilMs = sim::g_ms + 90000;
    hmi::g_playerBlocks = false;
    bootOnPlayerAndConnect();
    advance(55000);
    check(dmn::g_shows == 0, "busy: nothing taken yet");
    const uint64_t free = hmi::g_playerBusyUntilMs;
    advance(150000);
    check(dmn::g_shown && hmi::g_top == 13, "up by itself once the player takes requests");
    check(dmn::g_shownAt > free && dmn::g_shownAt - free <= 65000, "%u s after that",
          (unsigned)((dmn::g_shownAt - free) / 1000));
    knobFor(5000);
    check(g_in.blind == 0 && g_in.blindMenu == 0, "no blind input");
}

// The player takes our requests, but takes the screen back 0.8 s after it was left, for the first 30 s of the session
// (the car switching to its Bluetooth source). It is not a screen the car opened for the driver: Android Auto must not
// step aside until the entry is chosen, it must end up on screen by itself.
void playerTakesTheScreenBack() {
    hmi::g_playerBlocks = false;
    const uint64_t at = sim::g_ms;
    hmi::g_reassertUntilMs = at + 30000 + 30000;         // boot + 30 s: the phone connects about then
    const uint64_t connected = bootOnPlayerAndConnect();
    knobFor(30000, 300);                                 // the driver scrolls in Android Auto meanwhile
    check(hmi::g_reasserts >= 3, "the player took the screen back %d times", hmi::g_reasserts);
    // Each time, iDrive sits on the player for one request latency (400 ms here, of every 1.2 s cycle) before state 13
    // is back: the HMI's own delay, the least there can be with the picture kept up. Without the immediate re-request
    // it was the next status poll; without the player exemption, Android Auto was sent aside for good.
    check(g_in.blind * 3 <= g_in.phone, "while it did, %d of %d knob inputs reached the player (one latency each time)",
          g_in.blind, g_in.phone);
    const int blindBefore = g_in.blind;
    advance(15000);
    check(!dmn::g_userExit, "Android Auto was not sent aside for good");
    check(dmn::g_shown && hmi::g_top == 13, "it is on screen, iDrive on the blank state");
    check(eventsSince(connected) <= 40, "%u requests in all", (unsigned)eventsSince(connected));
    knobFor(10000);
    check(g_in.blind == blindBefore && g_in.blindMenu == 0, "no blind input afterwards");
}

// Another unit numbers the plugin states differently (state 13 = 50012): event 900 first asks for a state that is not
// there. Once state 13 has been shown (the favourite key), its id is learned, kept, and put into model 901; the next time
// Android Auto wants the screen from the player, event 900 brings it.
void learnsState13Id() {
    hmi::g_nativeState = true;
    hmi::g_state13Ctx = 50012;
    bootOnPlayerAndConnect();
    advance(20000);
    check(dmn::g_shows == 0, "50002 is not state 13 here: nothing taken");
    favouriteKey();
    advance(3000);
    check(dmn::g_shown && hmi::g_top == 13, "favourite key: on screen");
    check(hmi::g_model901 == 50012, "model 901 now holds %d", hmi::g_model901);
    std::string kept;
    {
        FILE* f = fopen((sim::root() + "/var/opt/aa/state13-id").c_str(), "r");
        char buf[32] = "";
        if (f) { if (fgets(buf, sizeof(buf), f)) kept = buf; fclose(f); }
    }
    check(kept == "50012\n", "kept for the next boot (%s)", kept.c_str());
    dmn::g_act = false;                                  // the phone goes away; iDrive waits on the blank state
    advance(3000);
    hardKey();                                           // the driver goes to iDrive...
    advance(2000);
    hmi::setTop(hmi::kPlayer);                           // ...and to its player
    advance(10000);
    dmn::g_act = true;                                   // the phone comes back
    const uint64_t back = sim::g_ms;
    advance(8000);
    check(dmn::g_shown && hmi::g_top == 13, "back from the player by itself");
    check(dmn::g_shownAt - back <= 7000, "%u ms after the phone came back", (unsigned)(dmn::g_shownAt - back));
    check(eventsSince(back, 900) >= 1, "through event 900");
}

struct Scenario { const char* name; void (*run)(); };
const Scenario kScenarios[] = {
    { "F30: start automatically, iDrive refuses the state from its own screens", &f30StartAutomatically },
    { "F30: the Android Auto entry opens Android Auto in one press", &f30EntryOpensAndroidAuto },
    { "a car that takes the state from anywhere: up by itself", &lenientCarComesUpByItself },
    { "a car that takes only our menu from anywhere (PR #127): up by itself", &menuFromAnywhereComesUpByItself },
    { "the phone reconnects: the hold is already there", &reconnectFindsTheHold },
    { "the phone does not come back: iDrive goes to its main menu after 30 s", &noReconnectGoesHome },
    { "the driver leaves the blank state while the phone is away", &driverLeavesDuringReconnectWait },
    { "MENU and BACK with the picture up: it stays up", &hardKeyKeepsThePicture },
    { "iDrive refuses for a while after a hard key: step aside, come back", &refusalStepsAsideAndComesBack },
    { "a warning the car opens: Android Auto steps aside", &carScreenStepsAside },
    { "a phone call with the picture up", &callKeepsThePicture },
    { "a phone call while Android Auto waits behind iDrive", &callDoesNotBringThePictureUp },
    { "reverse and back", &reverseAndBack },
    { "the driver exits Android Auto", &driverExit },
    { "a unit that never takes state 13", &unitThatNeverTakesTheState },
    { "an older daemon with the new app", &olderDaemon },
    { "starts on the player, which takes state 13 by its HMI id", &playerTakesNativeState },
    { "starts on the player, which takes the move to the Media/Radio list", &playerTakesNativeMoves },
    { "starts on the player, which refuses all; the driver leaves it", &playerRefusesAllDriverLeaves },
    { "starts on the player while the HMI is still busy for 90 s", &playerBusyAtBoot },
    { "starts on the player, which takes the screen back for 30 s", &playerTakesTheScreenBack },
    { "another unit's state numbering: state 13's id is learned", &learnsState13Id },
};

int rmOne(const char* path, const struct stat*, int, struct FTW*) { return remove(path); }

void printAppLog() {
    std::string p = sim::root() + "/tmp/nbt-aad-app.log";
    FILE* f = fopen(p.c_str(), "r");
    if (!f) return;
    std::vector<std::string> lines;
    char line[512];
    while (fgets(line, sizeof(line), f)) lines.push_back(line);
    fclose(f);
    printf("  ---- the iDrive app's log (last lines) ----\n");
    for (size_t i = lines.size() > 70 ? lines.size() - 70 : 0; i < lines.size(); ++i) printf("  | %s", lines[i].c_str());
}

} // namespace t

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IOLBF, 0);
    const size_t n = sizeof(t::kScenarios) / sizeof(t::kScenarios[0]);
    const std::string base = sim::root();
    int failed = 0;
    for (size_t i = 0; i < n; ++i) {
        if (argc > 1 && (size_t)atoi(argv[1]) != i + 1) continue;
        printf("[%u] %s\n", (unsigned)(i + 1), t::kScenarios[i].name);
        fflush(stdout);
        pid_t pid = fork();
        if (pid == 0) {
            char sub[32];
            snprintf(sub, sizeof(sub), "/s%u", (unsigned)(i + 1));
            sim::g_root = base + sub;                    // a head unit of its own
            mkdir(sim::g_root.c_str(), 0755);
            t::kScenarios[i].run();
            if (t::g_fail || argc > 2) t::printAppLog();
            fflush(stdout);
            _exit(t::g_fail ? 1 : 0);
        }
        int st = 0;
        if (pid < 0 || waitpid(pid, &st, 0) != pid || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
            ++failed;
            if (pid > 0 && WIFSIGNALED(st)) printf("  FAIL: the scenario crashed (signal %d)\n", WTERMSIG(st));
        }
    }
    nftw(base.c_str(), &t::rmOne, 16, FTW_DEPTH | FTW_PHYS);
    if (failed) {
        printf("test_hold_gate_sim: %d scenario(s) FAILED\n", failed);
        return 1;
    }
    printf("test_hold_gate_sim OK\n");
    return 0;
}
