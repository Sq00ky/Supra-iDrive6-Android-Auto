// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host simulation: the iDrive app itself (rhmiapp/nbt_aad_app.cpp) against a model of iDrive's focus-event rules, on
// timelines from car logs (F30, NBTevo_S19322I).
//
// The rules, read from HmiMain3D:
//  - A focus event is refused while one of iDrive's own popups is on top.
//  - A state opens only if its chain of parents is complete: event 52 does nothing until event 53 has opened the menu.
//  - Over 10 performed events of one id are forbidden until one of the app's screens has been up; refused ones do not count.
//  - A popup event of the app is not refused. The app's popup closes "Active calls", not an incoming call or a warning.
#include <arpa/inet.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <map>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace sim {

uint64_t g_ms = 10000;

int simClock(clockid_t, struct timespec* ts) {
    ts->tv_sec = (time_t)(g_ms / 1000);
    ts->tv_nsec = (long)(g_ms % 1000) * 1000000L;
    return 0;
}
time_t simTime(time_t* t) {
    const time_t v = 1800000000 + (time_t)(g_ms / 1000);
    if (t) *t = v;
    return v;
}

// The car's files live under a temp directory, a new one for every drive.
std::string& root() {
    static std::string s_root;
    if (s_root.empty()) {
        char tmpl[] = "/tmp/nbt-menu-first.XXXXXX";
        const char* d = mkdtemp(tmpl);
        s_root = d ? d : "/tmp";
    }
    return s_root;
}
std::string path(const char* p) {
    if (!p || p[0] != '/' || !strncmp(p, "/proc/", 6) || !strncmp(p, "/dev/null", 9)) return p ? p : "";
    const std::string full = root() + p;
    for (size_t i = root().size() + 1; i < full.size(); ++i)
        if (full[i] == '/') mkdir(full.substr(0, i).c_str(), 0755);
    return full;
}
FILE* simFopen(const char* p, const char* mode) { return fopen(path(p).c_str(), mode); }
int simOpen(const char* p, int flags, int mode = 0) { return open(path(p).c_str(), flags, mode); }
int simStat(const char* p, struct stat* st) { return stat(path(p).c_str(), st); }
int simAccess(const char* p, int m) { return access(path(p).c_str(), m); }
int simUnlink(const char* p) { return unlink(path(p).c_str()); }
int simMkdir(const char* p, mode_t m) { return mkdir(path(p).c_str(), m); }
int simRename(const char* a, const char* b) { return rename(path(a).c_str(), path(b).c_str()); }
DIR* simOpendir(const char* p) { return opendir(path(p).c_str()); }
void touch(const char* p) {
    FILE* f = simFopen(p, "w");
    if (f) fclose(f);
    chmod(path(p).c_str(), 0755);
}

void daemonMessage(const std::string& msg);
int daemonStart();
bool daemonAlive(int pid);

ssize_t simSendto(int, const void* buf, size_t n, int, const struct sockaddr*, socklen_t) {
    daemonMessage(std::string(static_cast<const char*>(buf), n));
    return (ssize_t)n;
}
int simSelect(int, fd_set*, fd_set*, fd_set*, struct timeval*) { return 0; }
int simKill(pid_t pid, int) {
    if (daemonAlive((int)pid)) return 0;
    errno = ESRCH;
    return -1;
}
int simSpawn(pid_t* pid, const char*, const posix_spawn_file_actions_t*, const posix_spawnattr_t*, char* const[],
             char* const[]) {
    *pid = (pid_t)daemonStart();
    return 0;
}

void* triggerWithValue();
bool g_noValueEvent = false;       // the framework lacks triggerEvent with a value
// Without the others the app builds its Runnable vtables itself.
void* simDlsym(void*, const char* name) {
    return !g_noValueEvent && !strcmp(name, "_ZN3bmw9PluginApp12triggerEventEjRKNS_6ParcelE") ? triggerWithValue() : NULL;
}

} // namespace sim

#define fopen(p, m)         sim::simFopen((p), (m))
#define open(...)           sim::simOpen(__VA_ARGS__)
#define stat(p, s)          sim::simStat((p), (s))
#define access(p, m)        sim::simAccess((p), (m))
#define unlink(p)           sim::simUnlink((p))
#define mkdir(p, m)         sim::simMkdir((p), (m))
#define rename(a, b)        sim::simRename((a), (b))
#define opendir(p)          sim::simOpendir((p))
#define sendto(...)         sim::simSendto(__VA_ARGS__)
#define select(...)         sim::simSelect(__VA_ARGS__)
#define kill(p, s)          sim::simKill((p), (s))
#define posix_spawn(...)    sim::simSpawn(__VA_ARGS__)
#define dlsym(h, n)         sim::simDlsym((h), (n))
#define clock_gettime(c, t) sim::simClock((c), (t))
#define time(t)             sim::simTime((t))
#define NBT_HOST_DAEMON_IDENTITY(p, out) (sim::daemonAlive(p) ? ((out).pid = (p), (out).started = 1, true) : false)
#include "../rhmiapp/nbt_aad_app.cpp"
#undef fopen
#undef open
#undef stat
#undef access
#undef unlink
#undef mkdir
#undef rename
#undef opendir
#undef sendto
#undef select
#undef kill
#undef posix_spawn
#undef dlsym
#undef clock_gettime
#undef time

// ---- the app framework ----------------------------------------------------------------------------------------------
namespace fw {
struct Posted { uint64_t due; void* runnable; };
std::vector<Posted> g_posted;
std::map<unsigned, bmw::ActionDelegate> g_actions;
std::map<std::pair<unsigned, unsigned>, bmw::ActionDelegate> g_handlers;
std::map<std::string, bmw::CdsDelegate> g_cds;
void* g_vtbl[2 + 34];
void slot(void*) {}

void cds(const char* prop, const std::string& json) {
    std::map<std::string, bmw::CdsDelegate>::iterator it = g_cds.find(prop);
    if (it == g_cds.end()) return;
    std::vector<unsigned short> w(json.begin(), json.end());
    w.push_back(0);
    bmw::BasicString<unsigned short> s(&w[0]);
    it->second.stub(it->second.object, s);
}
} // namespace fw

// ---- iDrive ---------------------------------------------------------------------------------------------------------
namespace hmi {

enum { kMain = 3, kMedia = 20, kCalls = 508, kRinging = 510, kCheckControl = 681, kCamera = 692, kDriveMode = 1695, kMenu = 50000, kAa = 50002, kOtherPlugin = 50009, kOwnPopup = 50031 };

int g_screen = kMain;
int g_popup = 0;                 // one of iDrive's own popups on top, 0 = none
bool g_ownPopup = false;         // the app's popup is open, below g_popup
bool g_popupWorks = true;        // iDrive opens the app's popup
bool g_popupBelow = false;       // ... but under "Active calls", which stays
bool g_popupReported = true;     // hmi.graphicalContext reports the app's popup
bool g_requestCloses = true;     // a performed focus event closes the app's popup
bool g_menuHasParent = false;
bool g_beenUp = false;           // one of our screens has been up
bool g_notices = true;           // iDrive sends the focus / visible notices of our states
const char* g_widget = "LT_Button_1Row";
std::map<unsigned, int> g_performed;
std::vector<std::pair<uint64_t, unsigned> > g_queue, g_log;

int top() { return g_popup ? g_popup : g_ownPopup ? (int)kOwnPopup : g_screen; }
bool held() { return top() == kAa; }

void context() {
    if (top() == kOwnPopup && !g_popupReported) return;
    char json[200];
    snprintf(json, sizeof(json), "{\"graphicalContext\":{\"visibleContext\":%d,\"focusIndex\":0,\"listIndex\":-1,"
             "\"widgetType\":\"%s\",\"menuTitle\":\"%s\"}}", top(), top() == kAa ? "GFXIDENTIFIER_INVALID" : g_widget,
             top() >= kMenu ? "Connected over USB" : "x");
    fw::cds("hmi.graphicalContext", json);
}

void notice(unsigned state, unsigned kind, bool v) {
    if (!g_notices) return;
    std::map<std::pair<unsigned, unsigned>, bmw::ActionDelegate>::iterator it = fw::g_handlers.find(std::make_pair(state, kind));
    if (it == fw::g_handlers.end()) return;
    bmw::Parcel p(v);
    it->second.stub(it->second.object, p);
}

void go(int screen) {
    const int old = g_screen;
    if (screen == old) return;
    g_beenUp |= screen == kMenu || screen == kAa;
    g_screen = screen;
    context();
    if (old == kMenu) notice(10, 1, false);
    if (old == kAa) { notice(13, 1, false); notice(13, kHandlerVisible, false); }
    if (screen == kMenu) notice(10, 1, true);
    if (screen == kAa) { notice(13, kHandlerVisible, true); notice(13, 1, true); }
}

void popup(int ctx) {
    if (ctx == kCalls) g_ownPopup = false;
    g_popup = ctx;
    context();
    if (g_screen == kAa) notice(13, 1, false);
}
void closePopup() {
    g_popup = 0;
    context();
    if (g_screen == kAa && !g_ownPopup) notice(13, 1, true);
}
void ownPopup(bool open) {
    if (open == g_ownPopup || (open && (!g_popupWorks || (g_popup && g_popup != kCalls)))) return;
    g_ownPopup = open;
    if (open && !g_popupBelow) g_popup = 0;
    context();
    if (!open && !g_popup && g_screen == kAa) notice(13, 1, true);
}

const unsigned kClose = 100000;  // added to the id of a popup event that closes

void perform(unsigned id) {
    if (id == kEvCallPopup || id == kEvCallPopup + kClose) { ownPopup(id == kEvCallPopup); return; }
    if (g_popup) return;
    if (!g_beenUp && g_performed[id] > 10) return;
    ++g_performed[id];
    if (g_ownPopup) {
        if (!g_requestCloses) return;
        ownPopup(false);
    }
    switch (id) {
    case 50: go(kMain); break;
    case 51: go(kMedia); break;
    case 52: if (g_menuHasParent) go(kAa); break;
    case 53: g_menuHasParent = true; go(kMenu); break;
    }
}

int sent(unsigned id, uint64_t from = 0, uint64_t to = ~0ull) {
    int n = 0;
    for (size_t i = 0; i < g_log.size(); ++i) n += g_log[i].second == id && g_log[i].first >= from && g_log[i].first < to;
    return n;
}

} // namespace hmi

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
Parcel::Parcel(bool value) { memset(m_storage, 0, sizeof(m_storage)); m_storage[0] = value; }
Parcel::~Parcel() {}
void Parcel::readBool(bool& value) const { value = m_storage[0] != 0; }
bool Parcel::readUInt8(unsigned char&) const { return false; }
bool Parcel::setDataPos(unsigned) { return false; }
TextID::TextID(unsigned id) : m_id(id), m_type(0x28) { (void)m_id; (void)m_type; }
ImageID::ImageID(unsigned id) : m_id(id), m_type(0x2b) { (void)m_id; (void)m_type; }
Variant::~Variant() { delete m_obj; }
template <typename K, typename V> Map<K, V>::~Map() {}
template <typename K, typename V> V& Map<K, V>::operator[](const K&) { static V v; return v; }
DataTableBase::DataTableBase(Map<unsigned, Variant>*, unsigned) { memset(m_storage, 0, sizeof(m_storage)); }
PluginApp::PluginApp(IDispatcher&, BasicString<char>, unsigned, unsigned, RHMIInterfaceVersion, const Bundle&, const Bundle&) {
    for (size_t i = 0; i < sizeof(fw::g_vtbl) / sizeof(fw::g_vtbl[0]); ++i) fw::g_vtbl[i] = reinterpret_cast<void*>(&fw::slot);
    *reinterpret_cast<void***>(this) = fw::g_vtbl + 2;
}
void PluginApp::addHandler(unsigned id, const ActionDelegate& h) { fw::g_actions[id] = h; }
void PluginApp::addHandler(unsigned id, unsigned type, const ActionDelegate& h) { fw::g_handlers[std::make_pair(id, type)] = h; }
void PluginApp::triggerEvent(unsigned id) {
    hmi::g_queue.push_back(std::make_pair(sim::g_ms + 20, id));
    hmi::g_log.push_back(std::make_pair(sim::g_ms, id));
}
static void triggerEvent(PluginApp*, unsigned id, const Parcel& p) {
    bool open = true;
    p.readBool(open);
    hmi::g_queue.push_back(std::make_pair(sim::g_ms + 20, open ? id : id + hmi::kClose));
    hmi::g_log.push_back(std::make_pair(sim::g_ms, open ? id : id + hmi::kClose));
}
void PluginApp::post(Runnable* r, unsigned ms) { fw::Posted p = { sim::g_ms + ms, r }; fw::g_posted.push_back(p); }
void PluginApp::updateModel(unsigned, const TextID&) {}
void PluginApp::updateModel(unsigned, const ImageID&) {}
void PluginApp::updateModel(unsigned, bool) {}
void PluginApp::updateModel(unsigned, const BasicString<char>&) {}
void PluginApp::updateModel(unsigned, const DataTableBase&) {}
void PluginApp::setProperty(unsigned, unsigned, const Parcel&) {}
void PluginApp::cdsAddPropertyChangedEventHandler(BasicString<char>& p, unsigned, const CdsDelegate& h) { fw::g_cds[p.raw()] = h; }
bool PluginApp::onInit() { return true; }
void PluginApp::onFinalize() {}
} // namespace bmw
void* sim::triggerWithValue() { return reinterpret_cast<void*>(&bmw::triggerEvent); }

// ---- nbt-aad --------------------------------------------------------------------------------------------------------
namespace dmn {
const int kPid = 4711;
bool g_alive = false, g_connected = false, g_wanted = true, g_camera = false, g_reverse = false, g_park = false;
bool g_overCamera = false, g_overPark = false;   // Android Auto chosen over them
bool g_overlay = false;
uint64_t g_showAt = 0, g_keyUntil = 0;
int g_input = 3;                 // overlay value while a car control is in use

// The picture steps aside for reverse, park assist and the camera, and comes up about 1 s after they end. The entry
// brings it back over park assist and the camera, not in reverse.
void tick() {
    const bool show = g_alive && g_connected && g_wanted && !g_reverse && (g_overCamera || !g_camera) && (g_overPark || !g_park);
    if (!show) { g_overlay = false; g_showAt = 0; }
    else if (!g_overlay && !g_showAt) g_showAt = sim::g_ms + 1000;
    else if (!g_overlay && sim::g_ms >= g_showAt) g_overlay = true;
    if (!g_alive) return;
    FILE* f = sim::simFopen("/dev/shmem/nbt-aad-state", "w");
    if (!f) return;
    fprintf(f, "%s %d %d 0 0 0\n", g_connected ? "connected" : "idle", kPid,
            !g_overlay ? 0 : sim::g_ms < g_keyUntil ? g_input : 1);
    fclose(f);
}
} // namespace dmn

void sim::daemonMessage(const std::string& m) {
    if (m == "show") { dmn::g_wanted = true; dmn::g_overCamera = dmn::g_camera; dmn::g_overPark = dmn::g_park; }
    else if (!m.compare(0, 4, "hide")) dmn::g_wanted = false;
    else if (!m.compare(0, 7, "camera ")) { dmn::g_camera = m != "camera 0"; if (!dmn::g_camera) dmn::g_overCamera = false; }
}
int sim::daemonStart() { dmn::g_alive = true; return dmn::kPid; }
bool sim::daemonAlive(int pid) { return dmn::g_alive && pid == dmn::kPid; }

// ---- running a drive ------------------------------------------------------------------------------------------------
static uint64_t g_leakMs = 0;    // Android Auto up, no popup, iDrive not on state 13: the knob reaches iDrive's screen
static uint64_t g_menuMs = 0;    // the part of it spent on our own menu
static uint64_t g_callMs = 0;    // Android Auto up, iDrive's "Active calls" on top: a push hangs up
static uint64_t g_popupMs = 0;   // the app's popup is open

static void runTo(double s) {
    const uint64_t end = (uint64_t)(s * 1000);
    while (sim::g_ms < end) {
        sim::g_ms += 50;
        for (size_t i = 0; i < hmi::g_queue.size();) {
            if (hmi::g_queue[i].first > sim::g_ms) { ++i; continue; }
            const unsigned id = hmi::g_queue[i].second;
            hmi::g_queue.erase(hmi::g_queue.begin() + (long)i);
            hmi::perform(id);
            i = 0;
        }
        if (sim::g_ms % 250 == 0) dmn::tick();
        for (size_t i = 0; i < fw::g_posted.size();) {
            if (fw::g_posted[i].due > sim::g_ms) { ++i; continue; }
            void* r = fw::g_posted[i].runnable;
            fw::g_posted.erase(fw::g_posted.begin() + (long)i);
            void** vt = *static_cast<void***>(r);
            reinterpret_cast<void (*)(void*)>(vt[2])(r);
            i = 0;
        }
        if (dmn::g_overlay && !hmi::g_popup && !hmi::held()) {
            g_leakMs += 50;
            if (hmi::g_screen == hmi::kMenu) g_menuMs += 50;
        }
        if (dmn::g_overlay && hmi::g_popup == hmi::kCalls) g_callMs += 50;
        if (hmi::g_ownPopup) g_popupMs += 50;
    }
}

static void carValue(const char* prop, const char* key, int v) {
    char json[64];
    snprintf(json, sizeof(json), "{\"%s\":%d}", key, v);
    fw::cds(prop, json);
}
static void gear(int g) { dmn::g_reverse = g == kReverseGear; carValue("driving.gear", "gear", g); }
static void park(int v) { dmn::g_park = v == kPdcActive; if (!dmn::g_park) dmn::g_overPark = false; carValue("sensors.PDCStatus", "PDCStatus", v); }
static void driveMode(int m) { carValue(kDriveModeProps[0], "mode", m); }
static void call(int state) {
    char json[80];
    snprintf(json, sizeof(json), "{\"callStatus\":{\"id\":0,\"state\":%d}}", state);
    fw::cds("communication.callStatus0", json);
}
static void pressEntry() {
    const bmw::ActionDelegate& d = fw::g_actions[kEntryAction];
    bmw::Parcel p(true);
    d.stub(d.object, p);
}
static void connectPhone() { dmn::g_connected = true; }
static void unplugPhone() { dmn::g_connected = false; }
static void pressHardKey() { dmn::g_keyUntil = sim::g_ms + 3000; }     // MENU, MEDIA...: forwarded to the phone

static void boot(bool autostart, bool warnings = true) {
    sim::root().clear();
    sim::g_ms = 12000;
    sim::touch("/opt/aa/nbt-aad");
    if (warnings) sim::touch(nbt::dataFile(kWarnFlag).c_str());
    if (autostart) sim::touch(nbt::dataFile(kAutostartFlag).c_str());
    char dummy[16];
    bmw::PluginApp* app = createApp(*reinterpret_cast<bmw::IDispatcher*>(dummy), "NbtAad",
                                    *reinterpret_cast<bmw::Bundle*>(dummy), *reinterpret_cast<bmw::Bundle*>(dummy));
    appOnInit(app);
    runTo(15);
    gear(3);
    park(3);
    driveMode(3);
    call(0);
    hmi::context();
}

static int g_failed = 0;
#define CHECK(cond) do { if (!(cond)) { ++g_failed; printf("    %s:%d: %s (t %.1f s, screen %d, leak %.1f s, sent 52x%d 53x%d)\n", \
    __FILE__, __LINE__, #cond, sim::g_ms / 1000.0, hmi::top(), g_leakMs / 1000.0, hmi::sent(52), hmi::sent(53)); } } while (0)

// The driving mode changes while the phone is connecting.
static void autostartUnderDriveModeDisplay() {
    boot(true);
    runTo(118.2);
    driveMode(4);
    hmi::popup(hmi::kDriveMode);
    runTo(119.2);
    connectPhone();
    runTo(126.3);
    hmi::closePopup();
    runTo(200);
    CHECK(hmi::held());
    CHECK(g_leakMs <= 2500);
    CHECK(g_menuMs <= 200);
}

// The display is up before the phone connects and closes 2.4 s after the autostart's last request for the menu.
static void autostartUnderEarlyDriveModeDisplay() {
    boot(true);
    runTo(37.6);
    driveMode(4);
    hmi::popup(hmi::kDriveMode);
    runTo(38.8);
    connectPhone();
    runTo(45.6);
    hmi::closePopup();
    runTo(120);
    CHECK(hmi::held());
    CHECK(g_leakMs <= 2500);
}

// Android Auto started from the entry with the camera view up.
static void entryUnderCamera() {
    boot(false);
    runTo(44.3);
    gear(kReverseGear);
    park(kPdcActive);
    hmi::popup(hmi::kCamera);
    runTo(45.9);
    pressEntry();
    runTo(55.5);
    connectPhone();
    runTo(66.3);
    gear(5);
    runTo(72.3);
    park(2);
    hmi::closePopup();
    runTo(150);
    CHECK(hmi::held());
    CHECK(g_leakMs <= 2500);
}

// Phone connected and Android Auto chosen while the camera view was up for 5 min.
static void chosenOverCamera() {
    boot(true);
    runTo(765.4);
    park(kPdcActive);
    hmi::popup(hmi::kCamera);
    runTo(831);
    connectPhone();
    runTo(839.9);
    pressEntry();
    runTo(1075.6);
    CHECK(dmn::g_overlay);
    pressHardKey();
    runTo(1078.4);                           // park assist stays on
    hmi::g_screen = hmi::kMedia;
    hmi::closePopup();
    runTo(1150);
    CHECK(hmi::held());
    CHECK(g_leakMs <= 2500);
}

// The driving-mode display stays up long after the app's first requests. The warnings rule may take the screen under it
// for a warning and step aside; choosing Android Auto again must then hold.
static void displayStaysUp() {
    boot(true);
    runTo(30);
    connectPhone();
    hmi::popup(hmi::kDriveMode);
    runTo(100);
    hmi::closePopup();
    runTo(110);
    CHECK(g_leakMs <= 2500);
    g_leakMs = 0;
    if (!dmn::g_overlay) pressEntry();
    runTo(120);
    CHECK(hmi::held());
    CHECK(g_leakMs <= 2500);
}

// hmi.graphicalContext reports the screen under the display before the display is really gone.
static void screenReportedEarly() {
    boot(true);
    runTo(37.6);
    driveMode(4);
    hmi::popup(hmi::kDriveMode);
    runTo(38.8);
    connectPhone();
    runTo(45.0);
    hmi::g_popup = 0;
    hmi::context();
    hmi::g_popup = hmi::kDriveMode;
    runTo(46.5);
    hmi::g_popup = 0;
    runTo(60);
    CHECK(hmi::held());
    CHECK(g_leakMs <= 2500);
}

// A Check Control message over Android Auto while the menu has not been opened yet: Android Auto steps aside for it.
static void warningBeforeTheMenu() {
    boot(true);
    runTo(30);
    hmi::popup(hmi::kDriveMode);
    connectPhone();
    runTo(50);
    CHECK(dmn::g_overlay);
    hmi::popup(hmi::kCheckControl);
    runTo(53);
    CHECK(!dmn::g_overlay);
}

// No popup in the way: the menu once, then state 13, and later returns to state 13 skip the menu.
static void ordinaryDrive() {
    boot(true);
    runTo(40);
    connectPhone();
    runTo(60);
    CHECK(hmi::held());
    CHECK(g_leakMs <= 2500);
    CHECK(hmi::sent(53) == 1 && hmi::sent(52) == 1);
    pressHardKey();
    runTo(60.5);
    hmi::go(hmi::kMain);
    runTo(70);
    CHECK(hmi::held());
    CHECK(hmi::sent(53) == 1);
}

// The driver opened our menu before Android Auto came up: no need to open it again.
static void menuOpenedByHand() {
    boot(false);
    runTo(20);
    pressEntry();
    runTo(25);
    CHECK(hmi::g_menuHasParent);
    hmi::go(hmi::kMain);
    runTo(26);
    connectPhone();
    runTo(40);
    CHECK(hmi::held());
    CHECK(hmi::sent(53) == 1);
}

// On some boots iDrive sends no focus / visible notice of our states at all: the app must not keep taking iDrive off
// state 13 to open the menu.
static void noNotices() {
    boot(true);
    hmi::g_notices = false;
    hmi::popup(hmi::kDriveMode);
    runTo(30);
    connectPhone();
    runTo(33.5);
    hmi::closePopup();
    runTo(50);
    if (!dmn::g_overlay) pressEntry();       // the warnings rule takes our own menu for a warning on such a boot
    runTo(60);
    CHECK(hmi::held());
    const int menus = hmi::sent(53);
    runTo(300);
    CHECK(hmi::held());
    CHECK(hmi::sent(53) == menus);
}

static void upToCall(bool warnings) {
    boot(true, warnings);
    runTo(30);
    connectPhone();
    runTo(50);
    CHECK(hmi::held());
}
static void startCall(int state) {
    hmi::popup(hmi::kCalls);
    runTo(sim::g_ms / 1000.0 + 0.05);
    call(state);
}

// A call is up when the autostart connects.
static void callWhileConnecting() {
    boot(true);
    runTo(30);
    hmi::popup(hmi::kCalls);
    call(2);
    connectPhone();
    runTo(45);
    CHECK(dmn::g_overlay && hmi::held() && !hmi::g_ownPopup);
    CHECK(g_callMs <= 2500);
    CHECK(g_menuMs <= 200);
    call(0);
    runTo(60);
    CHECK(dmn::g_overlay && hmi::held());
}

// The phone rings when the autostart connects: nothing is asked of iDrive until the call is taken or over.
static void ringingWhileConnecting() {
    boot(true);
    runTo(30);
    hmi::popup(hmi::kRinging);
    call(1);
    connectPhone();
    runTo(45);
    CHECK(hmi::sent(52) == 0 && hmi::sent(53) == 0 && hmi::sent(kEvCallPopup) == 0);
    startCall(2);
    runTo(60);
    CHECK(dmn::g_overlay && hmi::held());
}

// Android Auto comes up during a call while iDrive is on another screen, the menu never opened.
static void callOnAnotherScreen() {
    boot(false);
    runTo(20);
    hmi::popup(hmi::kCamera);
    pressEntry();
    runTo(25);
    hmi::closePopup();
    call(2);
    connectPhone();
    runTo(40);
    CHECK(dmn::g_overlay && hmi::held());
    CHECK(g_menuMs <= 200);
}

// iDrive's call screen comes up under Android Auto: the app's popup closes it and iDrive is on state 13 again.
static void callUnderAndroidAuto(bool warnings) {
    upToCall(warnings);
    const int holds = hmi::sent(52);
    startCall(2);
    runTo(70);
    CHECK(dmn::g_overlay && hmi::held() && !hmi::g_ownPopup);
    CHECK(g_callMs <= 1500);
    CHECK(hmi::sent(kEvCallPopup) == 1);
    CHECK(hmi::sent(52) == holds + 1);
    CHECK(g_popupMs <= 100);
    call(0);
    runTo(90);
    CHECK(dmn::g_overlay && hmi::held());
    CHECK(hmi::sent(kEvCallPopup) == 1 && hmi::sent(kEvCallPopup + hmi::kClose) == 0);
    hmi::go(hmi::kMenu);                     // BACK still returns to state 13 at once
    runTo(90.2);
    CHECK(hmi::held());
}
static void callWarningsOn() { callUnderAndroidAuto(true); }
static void callWarningsOff() { callUnderAndroidAuto(false); }

// Event 52 leaves the app's popup open: the app closes it itself.
static void callPopupStays() {
    upToCall(true);
    hmi::g_requestCloses = false;
    startCall(2);
    runTo(70);
    CHECK(dmn::g_overlay && hmi::held() && !hmi::g_ownPopup);
    CHECK(hmi::sent(kEvCallPopup) == 1 && hmi::sent(kEvCallPopup + hmi::kClose) == 1);
}

// The call ends, or Android Auto steps aside, while the app's popup is still up.
static void callEndsUnderPopup() {
    upToCall(true);
    hmi::g_requestCloses = false;
    startCall(2);
    for (double t = 50; !hmi::g_ownPopup && t < 55; t += 0.05) runTo(t);
    CHECK(hmi::g_ownPopup);
    call(0);
    runTo(60);
    CHECK(!hmi::g_ownPopup && hmi::held());
}
static void asideUnderPopup() {
    upToCall(true);
    hmi::g_requestCloses = false;
    startCall(2);
    for (double t = 50; !hmi::g_ownPopup && t < 55; t += 0.05) runTo(t);
    CHECK(hmi::g_ownPopup);
    dmn::g_wanted = false;
    runTo(60);
    CHECK(!hmi::g_ownPopup);
}

// The other side answers while the app's popup is still up.
static void answeredUnderPopup() {
    upToCall(true);
    hmi::g_requestCloses = false;
    startCall(3);
    for (double t = 50; !hmi::g_ownPopup && t < 55; t += 0.05) runTo(t);
    CHECK(hmi::g_ownPopup);
    call(2);
    runTo(60);
    CHECK(!hmi::g_ownPopup && hmi::held());
}

// Dialed from Android Auto; iDrive raises its call screen again when the other side answers.
static void outgoingCall() {
    upToCall(true);
    startCall(3);
    runTo(60);
    CHECK(hmi::held());
    startCall(2);
    runTo(70);
    CHECK(hmi::held());
    CHECK(g_callMs <= 3000);
    CHECK(hmi::sent(kEvCallPopup) == 2);
}

// Ringing and a second call waiting are iDrive's, on whatever screen; the popup comes once the call is taken.
static void incomingCall() {
    upToCall(true);
    hmi::popup(hmi::kRinging);
    call(1);
    runTo(55);
    hmi::popup(hmi::kCalls);
    runTo(60);
    CHECK(hmi::sent(kEvCallPopup) == 0);
    startCall(2);
    runTo(70);
    CHECK(hmi::held());
    call(9);
    hmi::popup(hmi::kRinging);
    runTo(75);
    hmi::popup(hmi::kCalls);
    runTo(80);
    CHECK(hmi::sent(kEvCallPopup) == 1);
}

// iDrive does not open the popup: three requests for a call, then nothing until the call changes.
static void callPopupRefused() {
    upToCall(true);
    hmi::g_popupWorks = false;
    startCall(2);
    runTo(100);
    CHECK(dmn::g_overlay);
    CHECK(hmi::sent(kEvCallPopup) == 3);
    call(0);
    runTo(101);
    hmi::closePopup();
    runTo(110);
    CHECK(hmi::held());
}

// The app's popup opens under iDrive's call screen, or iDrive does not report it: it must not outlive the call.
static void popupUseless(bool warnings) {
    upToCall(warnings);
    startCall(2);
    runTo(80);
    call(0);
    runTo(81);
    if (hmi::g_popup) hmi::closePopup();
    runTo(100);
    CHECK(!hmi::g_ownPopup && dmn::g_overlay && hmi::held());
}
static void popupBelow() { hmi::g_popupBelow = true; popupUseless(true); }
static void popupBelowWarningsOff() { hmi::g_popupBelow = true; popupUseless(false); }
static void popupNotReported() { hmi::g_popupReported = false; popupUseless(true); }

// The app cannot close its popup: it does not open it either.
static void popupCannotClose() {
    sim::g_noValueEvent = true;
    upToCall(true);
    startCall(2);
    runTo(80);
    CHECK(dmn::g_overlay && hmi::sent(kEvCallPopup) == 0);
}

// iDrive raises its call screen again and again in one call.
static void callScreenReturns() {
    upToCall(true);
    startCall(2);
    for (int i = 1; i <= 6; ++i) {
        runTo(50 + 10 * i);
        CHECK(hmi::held());
        hmi::popup(hmi::kCalls);
    }
    runTo(120);
    CHECK(hmi::held());
}

// Android Auto is not on screen: iDrive's call screen stays.
static void callWithoutAndroidAuto() {
    upToCall(true);
    dmn::g_wanted = false;
    runTo(55);
    startCall(2);
    runTo(80);
    CHECK(hmi::g_popup == hmi::kCalls);
    CHECK(hmi::sent(kEvCallPopup) == 0);
}

// Other popups that come up during the call are left alone.
static void warningDuringCall() {
    upToCall(true);
    startCall(2);
    runTo(60);
    CHECK(hmi::held());
    hmi::popup(hmi::kCheckControl);
    runTo(75);
    CHECK(hmi::g_popup == hmi::kCheckControl);
    CHECK(hmi::sent(kEvCallPopup) == 1);
}

// On a boot without notices of our states the popup still closes the call screen.
static void callWithoutNotices() {
    upToCall(false);
    hmi::g_notices = false;
    startCall(2);
    runTo(80);
    CHECK(hmi::g_popup != hmi::kCalls && !hmi::g_ownPopup);
    CHECK(hmi::sent(kEvCallPopup) <= 3);
}

// The driver opened the menu from the Media/Radio row and waits there, on a boot without notices.
static void noNoticesOnTheMenu() {
    boot(true);
    hmi::g_notices = false;
    runTo(25);
    hmi::g_menuHasParent = true;
    hmi::go(hmi::kMenu);
    runTo(40);
    connectPhone();
    runTo(60);
    if (!dmn::g_overlay) pressEntry();
    g_leakMs = 0;
    runTo(120);
    CHECK(hmi::held());
    CHECK(g_leakMs <= 3500);
}

// Android Auto comes up during a call and the menu was never open: the app's popup, the menu, then state 13.
static void callBeforeTheMenu() {
    boot(false);
    runTo(20);
    hmi::popup(hmi::kCamera);
    pressEntry();
    runTo(25);
    call(2);
    hmi::popup(hmi::kCalls);
    connectPhone();
    runTo(40);
    CHECK(dmn::g_overlay && hmi::held() && !hmi::g_ownPopup);
    CHECK(g_callMs <= 2500);
    CHECK(g_menuMs <= 200);
    call(0);
    runTo(60);
    CHECK(dmn::g_overlay && hmi::held());
}

// Android Auto comes up during a call, the menu never opened; iDrive's call screen stays a little longer than the call.
static void callScreenLingers(double lingers) {
    boot(false, false);
    hmi::g_popupWorks = false;
    runTo(20);
    hmi::popup(hmi::kCamera);
    pressEntry();
    runTo(25);
    call(2);
    hmi::popup(hmi::kCalls);
    connectPhone();
    runTo(60);
    CHECK(dmn::g_overlay);
    call(0);
    runTo(60 + lingers);
    hmi::closePopup();
    runTo(80);
    CHECK(dmn::g_overlay && hmi::held());
    CHECK(g_leakMs <= 2500);
}
static void callScreenLingers1s() { callScreenLingers(1.0); }
static void callScreenLingers2s() { callScreenLingers(2.0); }
static void callScreenLingers3s() { callScreenLingers(3.0); }

// The popup's own widget changes, then a warning replaces it: Android Auto still steps aside.
static void warningAfterWidgetChange() {
    boot(true);
    runTo(30);
    hmi::popup(hmi::kDriveMode);
    connectPhone();
    runTo(50);
    hmi::g_widget = "LT_Button_2Row";
    hmi::context();
    runTo(52.2);
    hmi::popup(hmi::kCheckControl);
    runTo(55);
    CHECK(!dmn::g_overlay);
}

// The knob is turned the moment our menu opens: state 13 still follows at once.
static void knobInUse() {
    boot(true);
    runTo(37.6);
    hmi::popup(hmi::kDriveMode);
    runTo(38.8);
    connectPhone();
    runTo(45.4);
    dmn::g_input = 5;
    pressHardKey();
    hmi::closePopup();
    runTo(60);
    CHECK(hmi::held());
    CHECK(g_menuMs <= 200);
}

// The phone is unplugged and plugged in again under the driving-mode display, without a restart of the head unit.
static void reconnectUnderDisplay() {
    boot(true, false);
    runTo(30);
    connectPhone();
    runTo(60);
    CHECK(hmi::held());
    unplugPhone();
    runTo(70);
    hmi::popup(hmi::kDriveMode);
    connectPhone();
    runTo(78);
    g_leakMs = 0;
    hmi::closePopup();
    runTo(100);
    CHECK(hmi::held());
    CHECK(g_leakMs <= 2500);
}

// A popup comes up between our menu and state 13 and closes onto the menu again.
static void popupOverTheMenu() {
    boot(true, false);
    runTo(30);
    connectPhone();
    for (double t = 30; hmi::g_screen != hmi::kMenu && t < 40; t += 0.05) runTo(t);
    hmi::popup(hmi::kDriveMode);
    runTo(45);
    g_leakMs = 0;
    hmi::closePopup();
    runTo(60);
    CHECK(hmi::held());
    CHECK(g_leakMs <= 2500);
}

// Without notices the app never learns that state 13 is up: new screens must not use up iDrive's limit of 10 requests.
static void noNoticesNewScreens() {
    boot(true, false);
    hmi::g_notices = false;
    runTo(30);
    connectPhone();
    runTo(40);
    const int before = hmi::sent(52);
    for (int i = 0; i < 10; ++i) {
        hmi::popup(hmi::kDriveMode);
        runTo(45 + 10 * i);
        hmi::closePopup();
        runTo(50 + 10 * i);
    }
    CHECK(hmi::held());
    CHECK(hmi::sent(52) == before);
}

// In reverse Android Auto is aside, also after the entry: iDrive's camera screens are left alone.
static void cameraScreensInReverse() {
    boot(false, false);
    runTo(20);
    pressEntry();                            // the menu has been open
    runTo(22);
    hmi::go(hmi::kMain);
    gear(kReverseGear);
    hmi::popup(hmi::kCamera);
    connectPhone();
    runTo(25);
    pressEntry();
    runTo(35);
    CHECK(!dmn::g_overlay);
    const int before = hmi::sent(52);
    hmi::popup(693);
    runTo(40);
    hmi::popup(hmi::kCamera);
    runTo(45);
    CHECK(hmi::sent(52) == before);
}

// A popup up for `s` seconds from the moment the phone connects, over iDrive's or another plugin's screen.
static void popupFor(double s, bool autostart, bool warnings, int under, bool menuWasOpen) {
    boot(autostart, warnings);
    if (menuWasOpen) {
        pressEntry();
        runTo(16);
    } else if (!autostart) {                 // under a popup, so the menu does not open
        hmi::popup(hmi::kCamera);
        pressEntry();
        runTo(16);
        hmi::closePopup();
    }
    runTo(38);
    hmi::g_screen = under;
    hmi::popup(hmi::kDriveMode);
    connectPhone();
    runTo(38 + s);
    hmi::closePopup();
    runTo(38 + s + 20);
    CHECK(g_leakMs <= 2500);
    if (!warnings) CHECK(dmn::g_overlay);    // with the warnings box on, Android Auto may step aside for the screen under it
    if (dmn::g_overlay) CHECK(hmi::held());
}

static int removeEntry(const char* p, const struct stat*, int, struct FTW*) { return remove(p); }

// One simulated drive in its own process: the app keeps its state in globals.
static bool drive(const char* name, void (*run)(), double s = -1, bool autostart = false, bool warnings = false, int under = 0,
                  bool menuWasOpen = false) {
    fflush(stdout);
    const pid_t pid = fork();
    if (pid == 0) {
        if (run) run();
        else popupFor(s, autostart, warnings, under, menuWasOpen);
        if (getenv("NBT_SIM_LOG")) {                     // print the app's log of every drive
            const std::string cmd = "cat " + sim::root() + "/tmp/nbt-aad-app.log";
            fflush(stdout);
            if (system(cmd.c_str())) {}
        }
        fflush(stdout);
        nftw(sim::root().c_str(), &removeEntry, 16, FTW_DEPTH | FTW_PHYS);
        _exit(g_failed ? 1 : 0);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    const bool ok = WIFEXITED(st) && WEXITSTATUS(st) == 0;
    if (!run && ok) return true;
    if (run) printf("  %s %s\n", ok ? "ok    " : "FAILED", name);
    else printf("  FAILED popup for %.2f s, %s, warnings %s, over %d\n", s,
                menuWasOpen ? "menu was open" : autostart ? "autostart" : "entry", warnings ? "on" : "off", under);
    return ok;
}

int main() {
    struct { const char* name; void (*run)(); } const kDrives[] = {
        { "driving mode changed while connecting", &autostartUnderDriveModeDisplay },
        { "driving mode changed before connecting", &autostartUnderEarlyDriveModeDisplay },
        { "entry under the camera view", &entryUnderCamera },
        { "Android Auto chosen over the camera view", &chosenOverCamera },
        { "display up for 70 s", &displayStaysUp },
        { "screen reported before the display is gone", &screenReportedEarly },
        { "Check Control message before the menu was opened", &warningBeforeTheMenu },
        { "ordinary drive", &ordinaryDrive },
        { "menu opened by hand before", &menuOpenedByHand },
        { "iDrive sends no notices", &noNotices },
        { "call while connecting", &callWhileConnecting },
        { "phone rings while connecting", &ringingWhileConnecting },
        { "Android Auto comes up in a call, iDrive elsewhere", &callOnAnotherScreen },
        { "call under Android Auto", &callWarningsOn },
        { "call under Android Auto, warnings off", &callWarningsOff },
        { "call, event 52 leaves our popup open", &callPopupStays },
        { "call ends while our popup is up", &callEndsUnderPopup },
        { "Android Auto steps aside while our popup is up", &asideUnderPopup },
        { "Android Auto comes up during a call", &callBeforeTheMenu },
        { "call answered while our popup is up", &answeredUnderPopup },
        { "outgoing call", &outgoingCall },
        { "incoming call, second call waiting", &incomingCall },
        { "call, iDrive refuses our popup", &callPopupRefused },
        { "call, our popup opens under iDrive's", &popupBelow },
        { "call, our popup opens under iDrive's, warnings off", &popupBelowWarningsOff },
        { "call, our popup is not reported", &popupNotReported },
        { "call, our popup could not be closed", &popupCannotClose },
        { "call screen returns", &callScreenReturns },
        { "call while Android Auto is aside", &callWithoutAndroidAuto },
        { "warning during a call", &warningDuringCall },
        { "call, iDrive sends no notices", &callWithoutNotices },
        { "no notices, waiting on the menu", &noNoticesOnTheMenu },
        { "call screen lingers 1 s", &callScreenLingers1s },
        { "call screen lingers 2 s", &callScreenLingers2s },
        { "call screen lingers 3 s", &callScreenLingers3s },
        { "warning after a widget change", &warningAfterWidgetChange },
        { "knob in use while the menu opens", &knobInUse },
        { "reconnect under the driving-mode display", &reconnectUnderDisplay },
        { "popup over our menu", &popupOverTheMenu },
        { "no notices, new screens", &noNoticesNewScreens },
        { "camera screens in reverse", &cameraScreensInReverse },
    };
    int failed = 0;
    for (size_t i = 0; i < sizeof(kDrives) / sizeof(kDrives[0]); ++i) failed += !drive(kDrives[i].name, kDrives[i].run);
    // Every popup length against the app's 1 s status poll, each set of conditions in a process of its own.
    pid_t sweep[12];
    int popups = 0;
    fflush(stdout);
    for (int c = 0; c < 12; ++c) {
        int bad = 0;
        sweep[c] = fork();
        for (double t = 0.5; t <= 14; t += 0.35) {
            if (sweep[c] == 0) bad += !drive("", NULL, t, c < 8 && c & 4, c & 1, c & 2 ? hmi::kOtherPlugin : hmi::kMain, c >= 8);
            else ++popups;
        }
        if (sweep[c] == 0) { fflush(stdout); _exit(bad); }
    }
    for (int c = 0; c < 12; ++c) {
        int st = 0;
        waitpid(sweep[c], &st, 0);
        failed += WIFEXITED(st) ? WEXITSTATUS(st) : 1;
    }
    nftw(sim::root().c_str(), &removeEntry, 16, FTW_DEPTH | FTW_PHYS);
    printf("test_menu_first: %d of %d drives failed\n", failed, (int)(sizeof(kDrives) / sizeof(kDrives[0])) + popups);
    return failed ? 1 : 0;
}
