// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// libNbtAad.so - NBT-AAD as a native iDrive "PluginApp" (same framework as BMW's SecurityMenu / ActiveSeating).
//
// HmiMain3D's CAppManager loads every <ro|rw>/Plugins/<Name>/<Name>.manifest at boot (no coding whitelist; the
// only gate is CSpecialAppsHelper = coding A4A / A4A_REMOTE_APPS / REMOTE_HMI / TOUCH_COMMAND). The manifest names
// this library, the UI description (NbtAad.xml) and the text/image DBs. The XML declares one entry button; its
// placement comes from the XML (applicationType="Custom" + insertStateID/insertAfterFocusID, like ActiveSeating),
// so iDrive itself creates and places the menu row. Pressing it opens our own menu (hmiState 10, pure XML hmiAction):
//   Start Android Auto  (raAction 21) - launches nbt-aad, or brings a running one to the front ("show");
//                                       the row reads "Connecting..." / "Open Android Auto" with the daemon state
//   Force Stop          (raAction 22) - "quit", then SIGTERM after 3 s, SIGKILL after 10 s
//   Restart             (raAction 23) - Force Stop, then Start
//   Settings            (hmiAction 80 -> hmiState 14) - five rows, one per submenu: Connection, Audio, Screen &
//                                       controls, Cluster & HUD, Diagnostics. Each is a child state of 14, so BACK
//                                       returns to it; the checkboxes and the deeper pages that used to sit on one
//                                       flat page live there (rhmiapp-39: they were rows of hmiState 10 before, which
//                                       kept the menu long; rhmiapp-107 split the page). The app refreshes the rows of
//                                       whichever page iDrive shows, on that page's focus notification
//   About               (hmiAction 25 -> hmiState 12) - one Richtext text, XML only
//   Restart iDrive      (raAction 490, Settings > Diagnostics) - reboots the head unit through
//                                       OnOffDSICommander ecureset;
//                                       two presses, refused while moving / during a software update
//                                       (rhmiapp/idrive_reboot.hpp; docs/idrive-reboot.md)
// When the phone connects after Start, the app sends iDrive back to the main menu (focusEvent 50 -> NativeStateID 1,
// the way BMW's ActiveSeating leaves its own screen), so stray knob presses under the Android Auto overlay land
// there and not on Force Stop / Restart. Those two rows are also ignored while the overlay is up.
// A second entry "Open Android Auto" (raAction 2, with a UUID so a favourite key can store it; also the one entry of
// NbtAad_Direct.xml) does the right thing in one press: connected -> Android Auto to the front; otherwise our menu
// opens (focusEvent 53) so the status shows, and nbt-aad is started if it isn't running (rhmiapp/entry_key.hpp).
//
// ABI (from libSecurityMenu.so / libAppFramework.A.so, see plugin/plugin_abi.hpp notes):
//   pluginAppInfo = { u16 1, u16 0, name, vendor, u32 rhmiVersion 1, create, destroy }
//   create(IDispatcher&, const char* name, const Bundle& params, const Bundle& config) -> IPluginApp*
//   bmw::PluginApp(IDispatcher&, BasicString<char>, 1, 0, RHMIInterfaceVersion 1, params, config)
//   PluginApp vtable (34 slots, no pure virtuals): 21 onError, 22 onInit, 23 onFinalize, 25 onCheckAppAvailable
//   PluginApp::addHandler(actionId, Delegate<bool, const Parcel&>{obj, stub})
// Our app object is a bmw::PluginApp built with the framework's own constructor; it gets its own copy of the
// PluginApp vtable with onInit/onError/onFinalize replaced (what a C++ subclass would do - we have no BMW headers).
//
// Files (rhmiapp-65): src/nbt_paths.hpp. The daemon and the hand-made switches (*.disable, a touched flag) are in the
// app dir, the checkbox flags and the bootloop guard in the data dir, nbt-aad.env in the conf dir: /opt/aa, /var/opt/aa
// and /opt/aa on a hand install, the NBTApps agent's folders in a package install. Which one it is, libraryLoaded()
// decides once, before create() and before any path is read.
//
// Logs (rhmiapp-10): slog major 0x4e41 always. Nothing is kept in RAM: with the "Save logs to USB" checkbox on, app
// lines go to <stick>/nbt-aad-app.log and the daemon writes <stick>/nbt-aad.log itself (src/usb_log.hpp); the
// daemon's stdout from here is /dev/null.
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <semaphore.h>
#include <signal.h>
#include <new>
#include <sys/stat.h>
#include <spawn.h>
#include <dirent.h>
#include <sys/wait.h>
#include <dlfcn.h>
#ifndef RTLD_DEFAULT
#define RTLD_DEFAULT ((void*)-2)   // QNX value
#endif
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>
#include "../src/usb_log.hpp"
#include "cds_parse.hpp"
#include "boot_guard.hpp"
#include "key_hook.hpp"     // key hook decisions (host-tested); the iDrive side is key_hook_idrive.hpp below
#include "dsi_hook.hpp"     // its DSI layer (host-tested); also included at file scope, before the namespace below
#include "../src/car/key_owner.hpp"   // whose keys: nbt-aad's record, read by the hook (host-tested); file scope for the same reason
#include "elf_got.hpp"      // how the hook finds its place on any firmware (host-tested); file scope as well
#include "overlay_watch.hpp"
#include "view_left.hpp"    // BACK out of the reverse / camera / park-assist view (host-tested)
#include "favourite_hold.hpp"   // favourite keys over Android Auto (host-tested)
#include "speller_input.hpp"   // the DPI page's speller (host-tested)
#include "hold_rules.hpp"     // focus loss under the driving-mode display (#400), iDrive's screen after our own
                              // audio source (#466); both host-tested in tests/test_hold_rules.cpp
#include "entry_key.hpp"
#include "../src/cluster/video_settings.hpp"
#include "../src/volume_style.hpp"
#include "../src/nbt_env.hpp"       // navApproachMenuChoice: what the Show directions page shows = what nbt-aad applies
#include "../src/car/key_assign.hpp"   // Controller buttons page (#474), shared with nbt-aad (host-tested)
#include "settings_watch.hpp"   // restart after a Settings change (rhmiapp-68)
#include "idrive_reboot.hpp"    // "Restart iDrive" row: confirmation + guard logic (host-tested)
#include "../src/favourite_colour.hpp"
#include "../src/status_hint.hpp"
#include "../src/idrive_language.hpp"
#include <vector>
#ifdef __QNX__
#include <sys/procfs.h>
#include <devctl.h>
#include <limits.h>
#include <sys/slog.h>
#include <sys/slogcodes.h>
#include <string>
#endif

#define NBT_AAD_APP_VERSION "rhmiapp-109 (" __DATE__ " " __TIME__ ")"

extern char** environ;

// ---- minimal declarations of BMW's RHMI app framework (libAppFramework.A.so / libCoreFramework.A.so) ----------
// Only names and parameter types matter (they produce the exported, mangled symbols); nothing here is defined.
namespace bmw {
class IDispatcher;
class Bundle;
class Runnable;
class Parcel {
public:
    explicit Parcel(bool value);             // _ZN3bmw6ParcelC1Eb (libCoreFramework), 0x14 bytes, polymorphic
    ~Parcel();                               // _ZN3bmw6ParcelD1Ev
    void readBool(bool& value) const;        // _ZNK3bmw6Parcel8readBoolERb (SecurityMenu_Base::onFocus)
    // A Parcel is a byte buffer ([0] data, [4] size, [16] read position); every read is bounds-checked and returns
    // false at the end (libCoreFramework 0xbe3c dataAvail, 0xbf00 readUInt8). Used to log what the speller sends.
    bool readUInt8(unsigned char& value) const;   // _ZNK3bmw6Parcel9readUInt8ERh
    bool setDataPos(unsigned pos);                // _ZN3bmw6Parcel10setDataPosEj (false past the end)
private:
    unsigned char m_storage[32];             // >= sizeof(bmw::Parcel) (0x14)
};
enum RHMIInterfaceVersion { RHMI_INTERFACE_VERSION_1 = 1 };

template <typename T> class BasicString {
public:
    BasicString(const T* s);                 // _ZN3bmw11BasicStringIcEC1EPKc
    BasicString(const BasicString& other);   // _ZN3bmw11BasicStringIcEC1ERKS1_
    ~BasicString();                          // _ZN3bmw11BasicStringIcED1Ev
    const T* raw() const { return m_data; }  // data pointer is the only member (see SecurityMenu)
private:
    T* m_data;
};

// Text-DB reference (libCoreFramework: ID::ID(id, 0x28) -> { u32 id, u32 type }, trivially destructible).
class TextID {
public:
    explicit TextID(unsigned id);            // _ZN3bmw6TextIDC1Ej
private:
    unsigned m_id;
    unsigned m_type;
};

// Image-DB reference ({u32 id, u32 type 0x2b}); updateModel(imageIdModel, ImageID(n)) re-points an icon.
class ImageID {
public:
    explicit ImageID(unsigned id);           // _ZN3bmw7ImageIDC1Ej
private:
    unsigned m_id;
    unsigned m_type;
};

// ---- list-model table (raListModel): libCoreFramework DataTableBase over a Map<unsigned, Variant> -----------------
// Layouts from libActiveSeating (startWidgetInit, Map::newAssoc, the ObjectContainer<TextID> vtable at 0x21408):
//   Variant          = one pointer to an IObjectContainer (deleted through vtable slot 1 by ~Variant)
//   IObjectContainer = vtable { ~D1, ~D0, type() const, clone() const }; ObjectContainer<TextID>: type() = 0x28
//   Map<unsigned,Variant> = { assoc** table, u32 hashSize 17, u32 count, assoc* free, MemoryBlock* blocks, u32 blockSize 10 }
//   DataTableBase(Map*, columns) = 8 bytes; cell (row, col) is map key row * columns + col
class Variant {
public:
    class IObjectContainer {
    public:
        virtual ~IObjectContainer() {}
        virtual int type() const = 0;
        virtual IObjectContainer* clone() const = 0;
    };
    template <typename T> class ObjectContainer : public IObjectContainer {
    public:
        explicit ObjectContainer(const T& v) : m_value(v) {}
        virtual int type() const;
        virtual IObjectContainer* clone() const { return new ObjectContainer<T>(m_value); }
    private:
        T m_value;
    };
    ~Variant();                              // _ZN3bmw7VariantD1Ev (deletes the container)
    IObjectContainer* m_obj;
};
template <> inline int Variant::ObjectContainer<TextID>::type() const { return 0x28; }

template <typename K, typename V> class Map {
public:
    Map() : m_table(0), m_hashSize(17), m_count(0), m_free(0), m_blocks(0), m_blockSize(10) {}
    ~Map();                                  // _ZN3bmw3MapIjNS_7VariantEED1Ev
    V& operator[](const K& key);             // _ZN3bmw3MapIjNS_7VariantEEixERKj
private:
    void* m_table;
    unsigned m_hashSize, m_count;
    void* m_free;
    void* m_blocks;
    unsigned m_blockSize;
};

class DataTableBase {
public:
    DataTableBase(Map<unsigned, Variant>* cells, unsigned columns); // _ZN3bmw13DataTableBaseC1EPNS_3MapIjNS_7VariantEEEj
private:
    unsigned char m_storage[16];             // 8 used (ActiveSeating keeps it in 8 bytes of stack)
};

template <typename R, typename A1, typename A2, typename A3, typename A4> struct Delegate {
    void* object;
    R (*stub)(void* object, A1 a1);
};
typedef Delegate<bool, const Parcel&, void, void, void> ActionDelegate;
typedef Delegate<bool, const BasicString<unsigned short>&, void, void, void> CdsDelegate;

const size_t kPluginAppStorage = 0x200;      // SecurityMenu's own members start at 0x160

class PluginApp {
public:
    PluginApp(IDispatcher& dispatcher, BasicString<char> name, unsigned major, unsigned minor,
              RHMIInterfaceVersion rhmi, const Bundle& params, const Bundle& config);
    void addHandler(unsigned actionId, const ActionDelegate& handler);
    // Notification handler for one of our hmiStates (type 1 = focus; the Parcel carries one bool "focused"):
    // SecurityMenu_Kommunikation::onInit registers addHandler(95 /*its hmiState*/, 1, ...).
    void addHandler(unsigned id, unsigned type, const ActionDelegate& handler);   // _ZN3bmw9PluginApp10addHandlerEjjRK...
    // Fires one of our XML <events>; a focusEvent whose targetModel is a NativeStateID raIntModel makes HmiMain3D
    // request that native state (ActiveSeating::onExitToSeatMenu: triggerEvent(23) -> NativeStateID 1789).
    void triggerEvent(unsigned eventId);                                          // _ZN3bmw9PluginApp12triggerEventEj
    void post(Runnable* runnable, unsigned delayMs);   // runs runnable->run() on the app thread after delayMs
    // Re-points a model at another text of our text DB. BMW's ActiveSeating sets its entry button text this way
    // (onInit: TextID(0x54) -> updateModel(2, ...)); we use it for the entry's "Connecting..." state.
    void updateModel(unsigned modelId, const TextID& text);   // _ZN3bmw9PluginApp11updateModelEjRKNS_6TextIDE
    void updateModel(unsigned modelId, const ImageID& image); // _ZN3bmw9PluginApp11updateModelEjRKNS_7ImageIDE
    void updateModel(unsigned modelId, bool value);           // _ZN3bmw9PluginApp11updateModelEjb (raBoolModel: checkbox)
    void updateModel(unsigned modelId, const DataTableBase& table); // _ZN3bmw9PluginApp11updateModelEjRKNS_13DataTableBaseE
    // Dynamic plain text (the Version labels): SecurityMenu fills its own VersionInfo label this way.
    void updateModel(unsigned modelId, const BasicString<char>& text); // _ZN3bmw9PluginApp11updateModelEjRKNS_11BasicStringIcEE
    // Component property: 1 enabled, 2 selectable, 3 visible, 8 LABEL_WAITINGANIMATION (iDrive's busy ring while any
    // component of the state has it set; HmiMain3D component -> state -> activity waitingAnimation).
    void setProperty(unsigned componentId, unsigned propertyId, const Parcel& value);   // _ZN3bmw9PluginApp11setPropertyEjjRKNS_6ParcelE
    // Car data (same call SecurityMenu uses for "specialvehicle.menucontrol"); value arrives as UTF-16 JSON text.
    void cdsAddPropertyChangedEventHandler(BasicString<char>& property, unsigned id, const CdsDelegate& handler);
    bool onInit();                           // base implementations, called from our overrides
    void onFinalize();
private:
    unsigned char m_storage[kPluginAppStorage];
};
} // namespace bmw

// Key hook: its own library is found by this symbol and kept loaded (key_hook_idrive.hpp pinLibrary).
extern "C" { __attribute__((visibility("default"))) int nbtKeyHookAnchor = 0; }

namespace {

const char* const kDisable    = "app.disable";              // in the app dir; the daemon is nbt::daemonPath()
const char* const kDaemonLog  = "/dev/null";               // the daemon opens its own USB log (usb_log.hpp)
const unsigned    kEntryAction = 2;          // <entryButton action="2"> / <raAction id="2"/> in NbtAad.xml
const char* const kGearProperty = "driving.gear";   // CDS property (libhmiremoting.so property table)
const char* const kGearFile    = "/dev/shmem/nbt-aad-gear";
const char* const kTunerProps[2] = { "entertainment.tuner.statusCurrentSource", "entertainment.tuner.statusMetaInfo" };
const char* const kTunerFile       = "/dev/shmem/nbt-aad-tuner";
// Park Distance Control / park assist state (libhmiremoting: CAN ParkingFunctions PDCStatus, published as
// {"PDCStatus":%d}). It changes when the driver presses the park-assist button as well as in reverse.
const char* const kPdcProperty = "sensors.PDCStatus";
// Car day/night for Android Auto's night mode (rhmiapp-15). libhmiremoting CCdsPropertyDayNightChange::onStatus
// @0x2171e0 formats '{"dayNightChangeOver":%u}' from the vehicle DayNight_ChangeOver signal. Raw value goes to the
// daemon ("daynight <n>", /dev/shmem/nbt-aad-daynight), which maps it like factory CarPlay does.
const char* const kDayNightProperty = "vehicle.dayNightChangeOver";
const char* const kDayNightFile     = "/dev/shmem/nbt-aad-daynight";
const char* const kPdcFile     = "/dev/shmem/nbt-aad-pdc";
const uint16_t    kDaemonCtlPort = 52790;    // nbt-aad control port (UDP 127.0.0.1)
const char* const kStateFile   = "/dev/shmem/nbt-aad-state";   // written by nbt-aad: "<idle|connecting|connected> <pid>"
const char* const kStatusOff   = "status.disable";             // in the app dir: keep the entry text static
const unsigned    kEntryTextModel = 3;       // <entryButton model="3"> = textIdModel 3 in NbtAad.xml
const unsigned    kTextDefault    = 1;       // "Android Auto"           (NbtAad_ALL_Texts.zip, make_db.py)
const unsigned    kTextConnecting = 2;       // "Android Auto: Connecting..."
const unsigned    kStatusPollMs   = 1000;
// Android Auto menu (NbtAad.xml): hmiState 10 with three rows, plus the Settings row (hmiState 14, the hub of the
// five Settings submenus) and the About row (hmiState 12). All of it is pure XML navigation (hmiAction 80 / 25 /
// 1555-1559); the focus handlers here only refresh the models of the page iDrive shows, so a box reads the saved flag
// the moment its page opens, however it was reached.
const unsigned    kMenuState      = 10;      // <hmiState id="10">
const unsigned    kSettingsState  = 14;      // <hmiState id="14" parentId="10">, "Settings": the five submenu rows
// The five Settings submenus (rhmiapp-107), each a child state of 14 so BACK lands back on Settings. They are the last
// states in NbtAad.xml: the framework numbers plugin states 50000 + XML order, so 10 (50000) and 13 (50002) must not
// move and every page added here sits above them.
const unsigned    kSettingsConnState    = 22;  // <hmiState id="22" parentId="14">, "Connection"
const unsigned    kSettingsAudioState   = 23;  // <hmiState id="23" parentId="14">, "Audio"
const unsigned    kSettingsScreenState  = 24;  // <hmiState id="24" parentId="14">, "Screen & controls"
const unsigned    kSettingsClusterState = 25;  // <hmiState id="25" parentId="14">, "Cluster & HUD"
const unsigned    kSettingsDiagState    = 26;  // <hmiState id="26" parentId="14">, "Diagnostics"
const unsigned    kActStart       = 21;      // <raAction id="21"/> row "Start Android Auto"
const unsigned    kActStop        = 22;      // <raAction id="22"/> row "Force Stop"
const unsigned    kActRestart     = 23;      // <raAction id="23"/> row "Restart"
// "Restart iDrive" (raAction 490) on the Settings page: the head unit's own ECU reset, two presses. Ids are in
// the raAction / textIdModel / component namespaces respectively (they share numbers in NbtAad.xml, so 490-495
// were checked in each pool separately).
const unsigned    kActIreboot     = 490;
const unsigned    kIrebootRowModel = 491;    // textIdModel: 54 idle / 55 "press again" / 56 "restarting"
const unsigned    kIrebootButton  = 492;
const unsigned    kStartRowModel  = 31;      // textIdModel of the Start row
// Status wording (rhmiapp-98): the entry row and the Start row say what nbt-aad is doing. Static text ids, because
// those rows are textIdModels; the daemon's status token picks which one.
const unsigned    kTextAaDefault    = 320;
const unsigned    kTextAaConnecting = 321;
const unsigned    kTextAaConnected  = 322;
const unsigned    kTextAaWaiting    = 323;
const unsigned    kTextAaNoWfd      = 324;
const unsigned    kTextAaNoCarplay  = 325;
// 326-331: the measured chain (carplay.ini -> wfd0 -> USB), emitted by the daemon as "state|carplay|wfd|usb|transport"
const unsigned    kTextAaCarplayWifi = 326;
const unsigned    kTextAaWfd         = 327;
const unsigned    kTextAaUsbOnly     = 328;
const unsigned    kTextAaWifiOk      = 329;
const unsigned    kTextAaUsbOk       = 330;
const unsigned    kTextAaConnecting2 = 331;
const unsigned    kTextAaWaitUsb     = 332;
const unsigned    kTextAaWaitCarplay = 333;
const unsigned    kTextAaWaitWfd     = 334;
const unsigned    kTextAaWaitWfdNet  = 335;   // waiting, Wi-Fi Direct is the network offered (rhmiapp-100)
const unsigned    kTextAaNoBt        = 336;   // phone on Bluetooth, never opened the Android Auto link: re-pair
const unsigned    kTextAaNoJoin      = 337;   // phone took the Wi-Fi details, never joined: re-pair
const unsigned    kTextAaCoding      = 338;
const unsigned    kTextAaNoWifi      = 340;   // no usable Wi-Fi in the car: use USB (rhmiapp-91)
const unsigned    kTextAaNoSsid      = 341;   // Wi-Fi Direct up, no group name: set it by hand (rhmiapp-91)
const unsigned    kTextAaNoPhone     = 339;   // no phone connected over Bluetooth (rhmiapp-90)   // car keeps refusing the link (ServiceRequestError): coding
const unsigned    kTextAaBtAudio     = 342;   // car refuses the link while the phone has no Bluetooth audio (#480)
const unsigned    kTextStart      = 10;      // "Start Android Auto"
const unsigned    kTextRowConnecting = 13;   // "Connecting..."
const unsigned    kTextRowOpen    = 14;      // "Open Android Auto"
const unsigned    kEvGoHome       = 50;      // <focusEvent id="50" targetModel="40"/>: NativeStateID 1 = iDrive main menu
const unsigned    kEvGoMediaList  = 51;      // <focusEvent id="51" targetModel="41"/>: NativeStateID 20 = Media/Radio list
const unsigned    kEvOpenMenu     = 53;      // <focusEvent id="53" target="10"/>: our menu (the Open Android Auto entry)
const int         kHomeWindowS    = 180;     // after Start, go home on "connected" only within this time
// Screen exclusivity (Fork F, rhmiapp-8x): while Android Auto is on screen, iDrive is held on our inert hmiState 13
// (focusEvent 52), the way iDrive holds its own ST_CarPlay state for native CarPlay. Knob turns / pushes / tilts and
// touches then land on that state (nothing selectable) instead of the iDrive menu underneath. iDrive still handles
// the hard keys itself (MENU / OPTION / MEDIA / COM / NAV / MAP leave the state; no PluginApp API can stop that), so
// leaving the state the way CarPlay is left = Android Auto steps aside ("hide" to the daemon). BACK only pops the
// state back to our menu (state 10, or its Settings page 14): we put iDrive straight back on state 13.
// NBT_AA_HOLD=0 in nbt-aad.env turns it off (old behaviour: once connected, iDrive goes to its main menu,
// NBT_MENU_RETURN).
const unsigned    kAaState        = 13;      // <hmiState id="13">
const unsigned    kEvHoldAa       = 52;      // <focusEvent id="52" target="13"/>
const unsigned    kHandlerFocus   = 1;       // addHandler(stateId, kind): FOCUS (Parcel bool)
const unsigned    kHandlerVisible = 11;      // VISIBLE (Parcel bool), as ActiveSeating registers it
const int         kReverseGear    = 2;       // CDS driving.gear value for R (daemon default NBT_GEAR_REVERSE)
const int         kPdcActive      = 1;       // sensors.PDCStatus 1 = park assist on (daemon default, NBT_PDC_ACTIVE)
// "Connecting" animation: the Media/Radio entry row has no busy property (entry buttons only take 3/23/53), so its icon
// (imageIdModel 4) cycles through 8 spinner frames (NbtAad_ALL_Images.zip 55010..55017); our menu's Start row uses the
// HMI's own busy ring (property 8 on button 61).
const unsigned    kEntryImageModel = 4;
const unsigned    kImgEntryIcon    = 55001;
const unsigned    kImgSpinFirst    = 55010;
const unsigned    kSpinFrames      = 8;
const unsigned    kSpinMs          = 200;
const unsigned    kStartButton     = 61;      // <button id="61"> (Start row)
const unsigned    kPropVisible    = 3;       // component property 3 = visible (PluginApp::setProperty)
const unsigned    kPropWaiting     = 8;       // LABEL_WAITINGANIMATION
// "Start automatically" checkbox (rhmiapp-7, called "Start with the car" before rhmiapp-19): <checkbox action="24"
// model="34"> in hmiState 14 (the Settings page since rhmiapp-39; it sat in hmiState 10 before). On = the flag file
// exists; then nbt-aad is launched kAutostartDelayS after the HMI loaded this app at boot (CAppManager onInit), so a
// phone that connects on its own gets Android Auto without opening the menu. The About row (hmiAction 25 -> hmiState
// 12) is XML only.
// The flag lives on the persistence partition: /var/opt is /fs/sda1/opt (qnx6, mounted rw at boot by create_sdc.sh,
// survives reboots; HmiMain3D itself writes /var/opt/hmi/data/ID5/RHMI-Cache there), in the data dir. /opt/aa is
// usually on the read-only application partition, so the app dir is only READ (a hand-made `touch /opt/aa/autostart`
// also counts). The same goes for every checkbox flag below: each constant is the file's name in both dirs.
const unsigned    kActAutostart    = 24;
const unsigned    kAutostartModel  = 34;
const char* const kAutostartFlag   = "autostart";
const long        kAutostartDelayS = 15;
// About page (hmiState 12): a non-selectable <list> on a Richtext raListModel holding a 1x1 table whose cell is
// TextID 17. The HMI wraps that text to the screen width and honours "\n" in the text DB. Same pattern as BMW's
// ActiveSeating intro (libActiveSeating StateTutorial::startWidgetInit: DataTableBase(&map, 1), map[0] = TextID(0x58),
// updateModel(274, table); state property 24 = 3). Plain labels / Richtext labels are one row, cut at ~34 characters.
const unsigned    kAboutModel      = 37;
// HUD profile (rhmiapp-82): radio buttons, BMW's own pattern (SecurityMenu.xml:1159). The
// choice is one word in /var/opt/aa/cluster; nbt-aad reads it when NBT_CLUSTER is unset. 6WB has no display
// driver yet, so it is offered with that stated and the daemon says so rather than quietly doing 6WA's job.
// BMW G-series (g30, #472) draws the arrows exactly like Toyota Supra (J29) - same Ethernet KOMBI, endpoint and
// handle (cluster/profiles/guidance.hpp) - and also turns the now playing list on by default (nbt_env.hpp
// kombiListDefault()), which j29 cannot: an unset profile reads j29 on every F-series car too.
const char* const kClusterFlag       = "cluster";
const unsigned    kClusterState      = 54;
const unsigned    kVolumeStyleState  = 55;
const unsigned    kVolumeStyleModels[nbt::kVolumeModeCount] = { 439, 441 };
// Car manufacturer choice (rhmiapp-96): /var/opt/aa/vehicle -> the daemon exports NBT_VEHICLE at start, and
// car_config.hpp then skips carplay.ini. "auto" keeps today's behaviour (carplay.ini decides).
// In the data dir (nbt_paths.hpp), so a package install's daemon finds what this page wrote.
static nbt::FilePath vehicleChoiceFile() { return nbt::dataFile("vehicle"); }
const char* const kVehicleNames[5]   = { "auto", "bmw", "toyota", "mini", "rollsroyce" };
const char* const kVehicleLabels[5]  = { "Auto (carplay.ini)", "BMW", "Toyota", "MINI", "Rolls-Royce" };
const unsigned    kVehicleActions[5] = { 421, 422, 423, 424, 425 };
const unsigned    kVehicleModels[5]  = { 450, 451, 452, 453, 454 };
const unsigned    kVehicleState      = 18;
const unsigned    kStatusModel       = 430;
std::string g_vehicleAtEntry;
// Index = the stored choice's position: append new profiles at the end (kF15Choice and the handlers count on it).
const unsigned    kClusterModels[]  = { 401, 402, 403, 455, 483, 1746 };
const char* const kClusterValues[]  = { "j29", "6wa", "6wb", "6wa-f15", "6wa-f30", "g30" };
const int kClusterCount = sizeof(kClusterValues) / sizeof(kClusterValues[0]);
const unsigned    kAboutText       = 17;
// "Save logs to USB" checkbox (rhmiapp-10): <checkbox action="26" model="38"> in hmiState 14, flag
// usblog (nbt::usblog). Off = no log files at all; on = both logs on the first /mnt/umass* stick.
const unsigned    kActUsbLog       = 26;
const unsigned    kUsbLogModel     = 38;
// "MENU key opens iDrive" checkbox (rhmiapp-14): <checkbox action="27" model="42"> in hmiState 14, flag file read by
// nbt-aad on every MENU press. Off (default) = MENU opens Android Auto's menu and iDrive is put back on the blank state.
const unsigned    kActMenuIdrive   = 27;
const unsigned    kMenuIdriveModel = 42;
const char* const kMenuIdriveFlag   = "menu-idrive";
// "Show driving mode changes" checkbox (rhmiapp-21): <checkbox action="28" id="69" model="44" textModel="45">, off by
// default. CDS driving.mode / driving.mode35up ('{"mode":%d}', libhmiremoting CCdsPropertyDrivingMode::onStatus;
// 15 / 63 = not valid; which one a car publishes depends on its variant) go to the daemon as "drivemode <prop> <n>";
// with the box ticked the daemon steps aside like in reverse so iDrive's driving-mode popup shows, then comes back.
const unsigned    kActDriveMode     = 28;
const unsigned    kDriveModeModel   = 44;
const char* const kDriveModeFlag    = "show-drivemode";
const char* const kDriveModeProps[2] = { "driving.mode", "driving.mode35up" };
// "Turn arrows in cluster/HUD" checkbox: <checkbox action="29" id="72" model="46" textModel="47">, off by default.
// Flag file read by nbt-aad once a second (kombi_nav): when on, Android Auto's turn-by-turn shows in the J29 cluster
// and HUD.
const unsigned    kActKombiNav      = 29;
const unsigned    kKombiNavModel    = 46;
const char* const kKombiNavFlag     = "kombi-nav";
const long        kUsbLogRecheckS  = 5;   // stick lookup cache: a stick plugged in later is found within 5 s
// "Show iDrive warnings" checkbox (rhmiapp-32): <checkbox action="30" id="73" model="48" textModel="49">, off by
// default. While Android Auto holds state 13, CDS hmi.graphicalContext publishes
// {"graphicalContext":{"visibleContext":N,"focusIndex":..,"widgetType":"..","menuTitle":".."}}
// (HmiMain3D emits it as '[DHCtrl] graphicalContextChanged: sending (VC, FI, LI)'), so a visibleContext other than
// our own state is iDrive showing something of its own: Check Control, the 360/front camera views, Intelligent
// Safety, the climate hard-key popup. Ticked: Android Auto steps aside and STAYS aside (a brake or oil-pressure
// warning must never sit under the picture) and the driver returns through the Android Auto entry, as with native
// CarPlay. Unticked: the context is still logged, which is the cheapest way to learn the ids.
const unsigned    kActWarnings     = 30;
const unsigned    kWarnModel       = 48;
const char* const kWarnFlag        = "show-warnings";
// "Android Auto over USB" checkbox (rhmiapp-40): <checkbox action="83" id="86" model="84" textModel="85"> on the
// Settings page, off by default. Flag file read by nbt-aad once at start (nbt_env.hpp usbEnabled(); NBT_USB in
// nbt-aad.env wins either way), so a change applies at the next Start / Restart.
const unsigned    kActUsbAa        = 83;
const unsigned    kUsbAaModel      = 84;
const char* const kUsbAaFlag       = "usb-aa";
// "Use Phone GPS" and "Use WiFi Direct Network" checkboxes (rhmiapp-44) on the Settings page, both off by default:
// <checkbox action="87" id="90" model="88" textModel="89"> and <checkbox action="91" id="94" model="92" textModel="93">.
// Flag files read by nbt-aad at start (nbt_env.hpp phoneGpsEnabled(), alt_wifi.hpp altWifiMode()); NBT_PHONE_GPS /
// NBT_ALT_WIFI in nbt-aad.env win either way, so a change applies at the next Start / Restart.
const unsigned    kActPhoneGps     = 87;
const unsigned    kPhoneGpsModel   = 88;
const char* const kPhoneGpsFlag    = "phone-gps";
const unsigned    kActWfdOnly      = 91;
const unsigned    kWfdOnlyModel    = 92;
const char* const kWfdOnlyFlag     = "wifi-direct";
// "Use Native Audio instead of Bluetooth" and "Native Functionality Media Controls Restore" (rhmiapp-45), both off by default:
// <checkbox action="120" id="123" model="121" textModel="122"> and <checkbox action="124" id="127" model="125"
// textModel="126">. Flag files read by nbt-aad at start (audio/config.hpp nativeAudioFlagSet(), nbt_env.hpp
// lciMediaKeysEnabled()); NBT_AUDIO_MODE / NBT_AUDIO_BT and NBT_LCI_MEDIA in nbt-aad.env win.
const unsigned    kActNativeAudio  = 120;
const unsigned    kNativeAudioModel = 121;
const char* const kNativeAudioFlag = "native-audio";
const unsigned    kActLciMedia     = 124;
const unsigned    kLciMediaModel   = 125;
const unsigned    kLciMediaCheckbox = 127;   // <checkbox action="124" id="127" model="125"> in NbtAad.xml
const char* const kLciMediaFlag    = "lci-media";
// "CarPlay compatibility" (rhmiapp-54-cpcompat), off by default: <checkbox action="159" id="162" model="160"
// textModel="161">. Flag file read by nbt-aad at start (nbt_env.hpp cpCompatEnabled()); NBT_CP_COMPAT in nbt-aad.env
// wins. Ids 155-158 are left to PR #167.
const unsigned    kActCpCompat     = 159;
const unsigned    kCpCompatModel   = 160;
const char* const kCpCompatFlag    = "carplay-compat";
// Firewall (pf_aa) rows on the Settings page (rhmiapp-47), under a separator after the checkboxes, worked like Start /
// Force Stop / Restart: <button action="132" id="135" model="134"> Install PF Rules, <button action="136" id="140"
// model="138"> Check PF Rules, <button action="137" id="141" model="139"> Uninstall PF Rules. Each press runs
// `nbt-aad --pf-install --load` / `--pf-check` / `--pf-uninstall --load` (pf_aa is built into the daemon, v1.9.44+) in
// the background; the row's own text shows the steps ("Writing rules..." -> "Rules successfully written" -> "Rules
// active") with iDrive's busy ring, then goes back to its label. pf_aa's output goes to the app log.
const unsigned    kActPfInstall    = 132;
const unsigned    kActPfCheck      = 136;
const unsigned    kActPfUninstall  = 137;
const unsigned    kPfRowModel[3]   = { 134, 138, 139 };   // textIdModels: install, check, uninstall

// Version page (hmiState 15)
const unsigned    kVersionState     = 15;
const unsigned    kVersionRowAction = 81;    // hmiAction 81 -> state 15
const unsigned    kVersionRowModel  = 165;   // textIdModel "Version"
const unsigned    kDaemonVerModel   = 163;   // raDataModel Richtext: daemon build tag
const unsigned    kAppVerModel      = 164;   // raDataModel Richtext: this app
// "Show directions" page (state 27, from Cluster & HUD by hmiAction 1610): when the next maneuver shows in the
// cluster and the HUD, NBT_KOMBI_NAV_APPROACH's four values as radio buttons (actions 1614..1617, models
// 1618..1621). The choice is one word in the data dir file kombi-nav-approach (nbt_env.hpp kNavApproachFileName),
// read by nbt-aad at start (cluster/nav_core.cpp approachFromEnv); NBT_KOMBI_NAV_APPROACH / _MI in nbt-aad.env win.
// It replaces the checkbox "Show directions at any distance" (rhmiapp-55-navset): that one's flag still means
// "At any distance" until a choice is made here, and every pick removes it.
const unsigned    kNavApproachState = 27;
const char* const kNavApproachValues[] = { "idrive", "time", "distance", "off" };
const unsigned    kNavApproachModels[] = { 1618, 1619, 1620, 1621 };
const int         kNavApproachCount = sizeof(kNavApproachValues) / sizeof(kNavApproachValues[0]);
const char* const kAnyDistFlag      = nbt::kNavAnyDistFlagName;
// "Display density (DPI)" page (state 28, from Screen & controls by hmiAction 1630): the DPI the phone draws Android
// Auto at. Actions 1637 / 1661 / 1635 step it by +1 / +5 / +10, 1638 / 1662 / 1636 by -1 / -5 / -10, 1639 resets it; model 1634 shows the value. The number
// is the data dir file vid-dpi (nbt_env.hpp kVidDpiFileName), read by nbt-aad when it connects (sdr_builder.cpp);
// NBT_VID_DPI in nbt-aad.env wins. nbt-aad writes its default to vid-dpi-default for this page.
const unsigned    kDpiState      = 28;
const unsigned    kDpiValueModel = 1634;
const unsigned    kDpiInputState = 29;     // "Type a value": iDrive's speller (raActions 1651 key, 1652 OK)
const unsigned    kDpiTypedModel = 1654;   // raDataModel: the typed value
const unsigned    kEvDpiPage     = 1656;   // <focusEvent id="1656" target="28"/>
const unsigned    kEvDpiInput    = 1657;   // <focusEvent id="1657" target="29"/>
// "Controller buttons" page (state 30, from Screen & controls by hmiAction 1670, #474): one row per function, each
// opening its own press-a-button page (states 31-38 = keys::functionKey(0..7)); raActions 1673 / 1674 = Standard / ID4
// layout radio rows (models 1677 / 1678). While a press-a-button page is up the app keeps keys::kLearnPath fresh;
// nbt-aad gives the next hard key that function, saves the data dir file "keys" and answers in kLearnDonePath; the app
// then brings the function's page back (events 1725-1732) showing "Saved". NBT_KEY_<SLOT> in nbt-aad.env wins.
const unsigned    kKeysState     = 30;
const unsigned    kKeysFnState0  = 31;
const unsigned    kKeysStdModel  = 1677;
const unsigned    kKeysId4Model  = 1678;
const unsigned    kKeysNowModel  = 1714;   // raDataModel: the buttons that do the page's function now
const unsigned    kKeysTextModel = 1723;   // raListModel: the press text (100045) or Saved (100046)
const unsigned    kKeysPressText = 100045;
const unsigned    kKeysSavedText = 100046;
const unsigned    kEvSettings    = 1749;   // <focusEvent id="1749" target="14"/>: the Settings page (OPTION key)
const unsigned    kEvKeysPage    = 1724;   // <focusEvent id="1724" target="30"/>
const unsigned    kEvKeysFn0     = 1725;   // 1725..1732 -> states 31..38
// "Song title in gauge cluster", off by default: <checkbox action="470" id="473" model="471" textModel="472">. Flag
// read by nbt-aad once a second (kombi_nav, cluster/nav_core.hpp mediaEnabledNow()): the song the phone plays is
// the cluster's idle text (the 6WA's street line) while no turn is up. NBT_KOMBI_MEDIA in nbt-aad.env wins.
const unsigned    kActKombiMedia    = 470;
const unsigned    kKombiMediaModel  = 471;
const char* const kKombiMediaFlag   = "kombi-media";
// "Day and time when no song plays" on the Cluster panel page (state 20, opened from Settings by hmiAction 1530):
// <checkbox action="1533" id="1536" model="1534" textModel="1535">. Flag file kombi-clock, read by nbt-aad every
// second (cluster/nav_core.cpp); NBT_KOMBI_CLOCK in nbt-aad.env wins. The song title box moved to that page too.
const unsigned    kClusterPanelState = 20;
const unsigned    kActKombiClock    = 1533;
const unsigned    kKombiClockModel  = 1534;
const char* const kKombiClockFlag   = "kombi-clock";
// "Media card instead of map (no route)" on the Cluster panel page: <checkbox action="1543" model="1544">, flag
// kombi-card. Its style on the Media card style page (state 21, from Settings by hmiAction 1540): radio 1547
// "Minimal" (model 1551) / 1548 "Square art" (model 1552), the flag kombi-card-square = square art. nbt-aad reads
// both every second (cluster/video/bridge.cpp); NBT_KOMBI_CARD / NBT_KOMBI_CARD_STYLE in nbt-aad.env win.
const unsigned    kMediaCardStyleState = 21;
const unsigned    kActKombiCard     = 1543;
const unsigned    kKombiCardModel   = 1544;
const char* const kKombiCardFlag    = "kombi-card";
const char* const kKombiCardSquareFlag = "kombi-card-square";
// The cluster picture's priority (cluster/video/picture_priority.hpp: OEM, third party, diagnostics, navigation, media),
// three boxes on the Cluster panel page, read by nbt-aad every second (cluster/video/bridge.cpp):
//   "Temperatures instead of map"   <checkbox action="1733" id="1736" model="1734" textModel="1735">, flag kombi-temps
//   "Temperatures in Fahrenheit"    <checkbox action="1737" id="1740" model="1738" textModel="1739">, flag kombi-temps-f
//   "Media card before navigation"  <checkbox action="1741" id="1744" model="1742" textModel="1743">, flag kombi-card-first
// NBT_KOMBI_TEMPS, NBT_KOMBI_TEMPS_UNIT and NBT_KOMBI_CARD_FIRST in nbt-aad.env win.
const unsigned    kActKombiTemps       = 1733;
const unsigned    kKombiTempsModel     = 1734;
const char* const kKombiTempsFlag      = "kombi-temps";
const unsigned    kActKombiTempsF      = 1737;
const unsigned    kKombiTempsFModel    = 1738;
const char* const kKombiTempsFFlag     = "kombi-temps-f";
const unsigned    kActKombiCardFirst   = 1741;
const unsigned    kKombiCardFirstModel = 1742;
const char* const kKombiCardFirstFlag  = "kombi-card-first";
// "Switch 2 Finger Gesture to Mute", off by default: <checkbox action="474" id="477" model="475" textModel="476">.
// Off: in native audio nbt-aad turns the two-finger gesture into next track. On: it sends nothing (two fingers is set
// to mute in iDrive, which mutes by itself). Flag read by nbt-aad at every gesture (src/nbt_env.hpp
// gestureSkipEnabled()), so no restart. NBT_GESTURE_SKIP in nbt-aad.env wins.
const unsigned    kActGestureMute   = 474;
const unsigned    kGestureMuteModel = 475;
const char* const kGestureMuteFlag  = "gesture-mute";
// "Nav prompts mixed into Music", off by default: <checkbox action="478" id="481" model="479" textModel="480">. Ticked =
// the marker exists = while AA music plays, prompts stay in the music mix (music ducked); unticked = prompts on the
// car's nav prompt channel (src/audio/config.hpp navPromptOwnChannel(), read by nbt-aad at every prompt, so no
// restart). NBT_SPEECH_OWN_CHANNEL in nbt-aad.env wins.
const unsigned    kActNavPromptOwn  = 478;
const unsigned    kNavPromptOwnModel = 479;
const char* const kNavPromptMixFlag = "nav-prompt-mix";
// "Disable Entertainment audio source", unticked by default: <checkbox action="486" id="489" model="487" textModel="488">.
// Native audio music plays on the car's Entertainment source (0x1d0 via A2I /input_stereo_0) by default; ticked = the
// browser source 0xb8 as before v1.9.124 (src/audio/config.hpp browserEntSetting, read by nbt-aad at start:
// leaving Settings restarts it).
const unsigned    kActBrowserEnt    = 486;
const unsigned    kBrowserEntModel  = 487;
const char* const kBrowserEntFlag   = "no-browser-ent";
// "Entertainment audio at 48 kHz", unticked by default: <checkbox action="500" id="503" model="501" textModel="502">.
// Ticked = the flag file exists = nbt-aad opens the Entertainment input at 48000 Hz instead of 44100, so the phone's
// 48 kHz media plays without resampling (src/audio/config.hpp entRateSetting, read by nbt-aad at start: leaving
// Settings restarts it). NBT_BROWSER_ENT_RATE in nbt-aad.env wins either way.
const unsigned    kActEnt48k        = 500;
const unsigned    kEnt48kModel      = 501;
const char* const kEnt48kFlag       = "ent-48k";
// "Show iDrive radio in Android Auto", off by default: <checkbox action="496" id="499" model="497" textModel="498">.
// Ticked = the flag file exists = nbt-aad advertises car local media (channel 18) and the iDrive radio (DAB and FM)
// shows in the Android Auto media tile (src/radio/radio_tile_config.hpp radioTileEnabled(), read once when the daemon
// starts, so leaving Settings restarts it). NBT_RADIO_TILE in nbt-aad.env wins either way.
const unsigned    kActRadioTile    = 496;
const unsigned    kRadioTileModel  = 497;
const char* const kRadioTileFlag   = "radio-tile";
const unsigned    kActNoLog         = 173;   // "Disable logging (performance test)" checkbox
const unsigned    kKombiVideoRow    = 1491;
const unsigned    kMapProfileState  = 19;
const unsigned    kNoLogModel       = 175;   // raBoolModel
const unsigned    kActSpeechBt      = 174;   // "Prompts on car radio (BT, beta)" checkbox
const unsigned    kSpeechBtModel    = 177;   // raBoolModel
const char* const kSpeechBtFlag     = "speech-bt";
const unsigned    kActBtAutoSource = 181;
const unsigned    kBtAutoSourceModel = 182;
const char* const kNoBtAutoSourceFlag = "no-bt-auto-source";
const char* const kNoLogFlag        = "no-log";
const unsigned    kPfRowButton[3]  = { 135, 140, 141 };
const unsigned    kPfRowLabel[3]   = { 29, 30, 31 };      // Install / Check / Uninstall PF Rules
enum { kTxtPfWriting = 32, kTxtPfWritten = 33, kTxtPfActive = 34, kTxtPfChecking = 35, kTxtPfInPlace = 36,
       kTxtPfInPlaceIdle = 37, kTxtPfMissing = 38, kTxtPfRemoving = 39, kTxtPfRemoved = 40, kTxtPfStockOff = 41,
       kTxtPfNotActive = 42, kTxtPfFailed = 43 };
const char* const kPfAaOut         = "/dev/shmem/nbt-aad-pf_aa.out";
const char* const kPfAaEmbedMark   = "(built into nbt-aad)";   // in nbt-aad's pf_aa banner (src/pf_aa_embed.cpp)
const char* const kGctxProperty    = "hmi.graphicalContext";
const char* const kGctxFile        = "/dev/shmem/nbt-aad-gctx";
// DSC / DTC button: "same as sport mode" - CDS driving.DSCActive flips when the button changes the stability
// program, so the daemon steps aside for iDrive's own display for a few seconds, like a driving-mode change.
const char* const kDscProperty     = "driving.DSCActive";

// nbt-aad.env in the conf dir (src/nbt_paths.hpp), NULL when there is none.
FILE* openDaemonEnv() { return fopen(nbt::confFile(nbt::kDaemonEnvName).c_str(), "r"); }

// One setting of nbt-aad.env as the daemon sees it: the last assignment wins, the value cut at its line ending.
// True when the variable is in the file.
bool envFileText(const char* name, char* out, size_t n) {
    FILE* f = openDaemonEnv();
    if (!f) return false;
    char line[160];
    const size_t k = strlen(name);
    bool found = false;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, name, k) != 0 || line[k] != '=') continue;
        const char* p = line + k + 1;
        while (*p == ' ' || *p == '\t') ++p;
        size_t l = strlen(p);
        while (l && (p[l - 1] == '\n' || p[l - 1] == '\r' || p[l - 1] == ' ')) --l;
        if (l >= n) l = n - 1;
        memcpy(out, p, l);
        out[l] = 0;
        found = true;
    }
    fclose(f);
    return found;
}

// The on/off value of one setting of nbt-aad.env: -1 not there (or a word nbt::envFlag does not know), 0 / 1.
int envFileFlag(const char* name) {
    char v[24];
    if (!envFileText(name, v, sizeof(v)) || !v[0]) return -1;
    if (!strcmp(v, "0") || !strcmp(v, "off") || !strcmp(v, "no") || !strcmp(v, "false")) return 0;
    if (!strcmp(v, "1") || !strcmp(v, "on") || !strcmp(v, "yes") || !strcmp(v, "true")) return 1;
    return -1;
}

// PluginApp vtable slots (index from the address point)
enum { kSlotOnError = 21, kSlotOnInit = 22, kSlotOnFinalize = 23, kVtblSlots = 34 };

// App log file: <stick>/nbt-aad-app.log while "Save logs to USB" is on and a stick is mounted, else none. The
// lookup (flag + /mnt scan) is cached for kUsbLogRecheckS; usbLogRecheck() forces the next call to look again.
pthread_mutex_t g_logMutex = PTHREAD_MUTEX_INITIALIZER;
char   g_appLogPath[192] = "";
time_t g_appLogChecked = 0;
bool   g_appLogRotated = false;

void usbLogRecheck() {
    pthread_mutex_lock(&g_logMutex);
    g_appLogChecked = 0;
    pthread_mutex_unlock(&g_logMutex);
}

bool appLogPath(char* out, size_t n) {
    pthread_mutex_lock(&g_logMutex);
    time_t now = time(NULL);
    if (!g_appLogChecked || now - g_appLogChecked >= kUsbLogRecheckS || now < g_appLogChecked) {
        g_appLogChecked = now;
        char stick[128];
        if (nbt::usblog::enabled() && nbt::usblog::findStick(stick, sizeof(stick))) {
            if (!g_appLogRotated) {                       // size check once per HMI run
                char keep[16];
                nbt::usblog::logPath(g_appLogPath, sizeof(g_appLogPath), stick, nbt::usblog::kAppName,
                                     nbt::usblog::kMaxBytes,
                                     nbt::usblog::keepCount(envFileText("NBT_USB_LOG_KEEP", keep, sizeof(keep))
                                                                ? keep : NULL));
                g_appLogRotated = true;
            } else {
                snprintf(g_appLogPath, sizeof(g_appLogPath), "%s/%s", stick, nbt::usblog::kAppName);
            }
        } else {
            g_appLogPath[0] = 0;
        }
    }
    bool ok = g_appLogPath[0] != 0;
    if (ok) snprintf(out, n, "%s", g_appLogPath);
    pthread_mutex_unlock(&g_logMutex);
    return ok;
}

// RAM log /dev/shmem/nbt-aad-app.log (v1.8.67) while no USB log is open: fresh per HMI run, hard 5 MB cap (then off
// for the run). NBT_RAM_LOG=0 in nbt-aad.env turns it off. The first line is the version banner.
bool envFlagOn(const char* name, bool def);
nbt::ramlog::Capped g_ramLog;
int g_ramLogOn = -1;   // NBT_RAM_LOG, read once

// "Disable logging (performance test)": one flag silences the app log, the RAM log and slog. Cached, because
// this runs per line and the check must not become the cost we are trying to measure.
int g_loggingOffCache = -1;                 // -1 unknown; cleared by every toggle
void resetLoggingOff() { g_loggingOffCache = -1; }
bool loggingOff() {
    int& s = g_loggingOffCache;
    if (s >= 0) return s == 1;
    s = 0;
    const char* e = getenv("NBT_NO_LOG");
    if (e && *e) s = (e[0] != '0');
    else if (nbt::flagSet(kNoLogFlag)) s = 1;
    else {
        FILE* f = openDaemonEnv();
        if (f) {
            char line[160];
            while (fgets(line, sizeof(line), f))
                if (!strncmp(line, "NBT_NO_LOG=", 11)) { s = line[11] != '0'; break; }
            fclose(f);
        }
    }
    return s == 1;
}

void ramLog(const char* line, size_t n) {
    if (loggingOff()) return;
    pthread_mutex_lock(&g_logMutex);
    if (g_ramLogOn < 0) g_ramLogOn = envFlagOn("NBT_RAM_LOG", true) ? 1 : 0;
    if (g_ramLogOn == 1) {
        if (!g_ramLog.opened) {
            char v[96], b[320];
            nbt::huVersion(v, sizeof(v));
            int bn = snprintf(b, sizeof(b), "---- nbt-aad-app RAM log (%s, 5 MB cap) ----\n  Build: %s\n"
                              "  HU software / nav version: %s\n", nbt::ramlog::kAppPath, NBT_AAD_APP_VERSION, v);
            if (bn > 0 && bn < (int)sizeof(b)) nbt::ramlog::append(g_ramLog, nbt::ramlog::kAppPath, b, (size_t)bn);
        }
        nbt::ramlog::append(g_ramLog, nbt::ramlog::kAppPath, line, n);
    }
    pthread_mutex_unlock(&g_logMutex);
}

void alog(const char* fmt, ...) {
    if (loggingOff()) return;                        // "Disable logging (performance test)"
    char msg[384];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    char line[448];
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    int n = snprintf(line, sizeof(line), "[%5ld.%03ld] [NbtAadApp] %s\n", (long)ts.tv_sec, (long)(ts.tv_nsec / 1000000), msg);
    if (n < 0) return;
    if (n >= (int)sizeof(line)) n = (int)sizeof(line) - 1;
    char path[192];
    bool usb = appLogPath(path, sizeof(path));
    int fd = usb ? open(path, O_WRONLY | O_CREAT | O_APPEND, 0666) : -1;
    if (!usb) ramLog(line, (size_t)n);
#ifndef __QNX__
    if (fd < 0) fd = open("/tmp/nbt-aad-app.log", O_WRONLY | O_CREAT | O_APPEND, 0666);   // host tests
#endif
    if (fd >= 0) {
        ssize_t w = write(fd, line, (size_t)n);
        (void)w;
        close(fd);
    }
#ifdef __QNX__
    slogf(_SLOG_SETCODE(0x4e41, 1), _SLOG_INFO, "[NbtAadApp] %s", msg);
#endif
}

bool fileExists(const char* p) {
    struct stat st;
    return stat(p, &st) == 0;
}

// ---- launching the daemon (same as plugin/nbt_aad_plugin.cpp) ---------------------------------------------------
time_t g_lastLaunch = 0;

struct DaemonIdentity { pid_t pid; uint64_t started; };
DaemonIdentity g_launchedDaemon = { 0, 0 };
DaemonIdentity g_stoppingDaemon = { 0, 0 };

bool sameDaemonIdentity(const DaemonIdentity& a, const DaemonIdentity& b) {
    return a.pid > 1 && a.started != 0 && a.pid == b.pid && a.started == b.started;
}

bool daemonExecutablePath(const char* kernelPath, char* path, size_t size) {
    if (!kernelPath || !kernelPath[0] || !path || size < 2) return false;
    // QNX MAPDEBUG_BASE returns a kernel-root-relative name, not a name relative to HmiMain3D's cwd.
    int n = snprintf(path, size, "%s%s", kernelPath[0] == '/' ? "" : "/", kernelPath);
    return n > 0 && (size_t)n < size;
}

enum DaemonIdentityResult { IDENTITY_UNAVAILABLE, IDENTITY_VERIFIED, IDENTITY_OTHER };

// procfs/maps can disappear before kill(pid, 0) observes exit. Only positive identity evidence means "other".
DaemonIdentityResult queryDaemonIdentity(int pid, DaemonIdentity& out, const DaemonIdentity* captured = NULL) {
    out.pid = 0;
    out.started = 0;
    if (pid <= 1) return IDENTITY_UNAVAILABLE;
#ifdef __QNX__
    char path[48];
    snprintf(path, sizeof(path), "/proc/%d/as", pid);
    int fd = open(path, O_RDONLY);
    if (fd < 0) return IDENTITY_UNAVAILABLE;
    procfs_info info;
    struct { procfs_debuginfo info; char path[PATH_MAX]; } map;
    memset(&info, 0, sizeof(info));
    memset(&map, 0, sizeof(map));
    bool infoOk = devctl(fd, DCMD_PROC_INFO, &info, sizeof(info), 0) == EOK;
    if (!infoOk || !info.start_time) { close(fd); return IDENTITY_UNAVAILABLE; }
    out.pid = info.pid;
    out.started = info.start_time;
    if (info.pid != pid || (captured && !sameDaemonIdentity(*captured, out))) {
        close(fd);
        return IDENTITY_OTHER;
    }
    bool mapOk = devctl(fd, DCMD_PROC_MAPDEBUG_BASE, &map, sizeof(map), 0) == EOK;
    close(fd);
    struct stat expected, actual;
    char executable[PATH_MAX + 1];
    if (!mapOk || !map.info.path[0] ||
        !daemonExecutablePath(map.info.path, executable, sizeof(executable)) ||
        stat(nbt::daemonPath(), &expected) != 0 || stat(executable, &actual) != 0) return IDENTITY_UNAVAILABLE;
    if (expected.st_dev != actual.st_dev || expected.st_ino != actual.st_ino) return IDENTITY_OTHER;
    return IDENTITY_VERIFIED;
#else
    (void)captured;
    return IDENTITY_UNAVAILABLE;
#endif
}

// A state-file PID, or a PID retained from spawn(), is not enough to signal a process after PID reuse.
bool readDaemonIdentity(int pid, DaemonIdentity& out) {
    return queryDaemonIdentity(pid, out) == IDENTITY_VERIFIED;
}

bool pidAlive(int pid);

bool launchedDaemonAlive(DaemonIdentity& out) {
    DaemonIdentityResult identity = queryDaemonIdentity((int)g_launchedDaemon.pid, out, &g_launchedDaemon);
    if (identity == IDENTITY_VERIFIED) return true;
    if (identity == IDENTITY_UNAVAILABLE && pidAlive((int)g_launchedDaemon.pid)) return false;
    g_launchedDaemon.pid = 0;
    g_launchedDaemon.started = 0;
    return false;
}

pid_t launchDaemon() {
    time_t now = time(NULL);
    if (g_lastLaunch && now - g_lastLaunch < 3) { alog("launch ignored (pressed again within 3 s)"); return -1; }
    g_lastLaunch = now;
    if (!fileExists(nbt::daemonPath())) { alog("launch: %s not found", nbt::daemonPath()); return -1; }

    static char envbuf[64][160];   // PATH + up to 63 settings of nbt-aad.env
    char* envp[64 + 96];
    int ne = 0;
    strcpy(envbuf[0], "PATH=/bin:/usr/bin:/opt/os/bin:/opt/sys/bin:/opt/core/bin:/opt/car/bin:/fs/sda0/opt/mm/bin");
    envp[ne++] = envbuf[0];
    int nb = 1;
    FILE* f = openDaemonEnv();
    if (f) {
        char line[160];
        while (nb < 64 && fgets(line, sizeof(line), f)) {
            size_t l = strlen(line);
            while (l && (line[l - 1] == '\n' || line[l - 1] == '\r' || line[l - 1] == ' ')) line[--l] = 0;
            if (!l || line[0] == '#' || !strchr(line, '=')) continue;
            strcpy(envbuf[nb], line);
            envp[ne++] = envbuf[nb++];
        }
        fclose(f);
    }
    // No env file: nothing is added, the daemon's own defaults apply (Bluetooth audio unless "Use Native Audio instead
    // of Bluetooth" is ticked). Until rhmiapp-51 NBT_AUDIO_BT=1 was added here, and since that setting outranks the
    // checkbox, the checkbox (and the LCI media keys behind it) did nothing on a car without an env file.
    for (char** e = environ; e && *e && ne < (int)(sizeof(envp) / sizeof(envp[0])) - 1; ++e) {
        if (strncmp(*e, "PATH=", 5) == 0) continue;
        envp[ne++] = *e;
    }
    envp[ne] = NULL;

    char* argv[] = { const_cast<char*>(nbt::daemonPath()), NULL };
    int in  = open("/dev/null", O_RDONLY);
    int out = open(kDaemonLog, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (in < 0 || out < 0) {
        alog("launch: cannot open /dev/null or %s (errno %d)", kDaemonLog, errno);
        if (in >= 0) close(in);
        if (out >= 0) close(out);
        return -1;
    }
#ifdef __QNX__
    int fdmap[3] = { in, out, out };
    struct inheritance inh;
    memset(&inh, 0, sizeof(inh));
    inh.flags = SPAWN_SETGROUP | SPAWN_SETSIGDEF | SPAWN_SETSIGMASK | SPAWN_NOZOMBIE;
    inh.pgroup = SPAWN_NEWPGROUP;
    sigfillset(&inh.sigdefault);
    sigemptyset(&inh.sigmask);
    pid_t pid = spawn(nbt::daemonPath(), 3, fdmap, &inh, argv, envp);
#else
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, in, 0);
    posix_spawn_file_actions_adddup2(&fa, out, 1);
    posix_spawn_file_actions_adddup2(&fa, out, 2);
    pid_t pid = -1;
    if (posix_spawn(&pid, nbt::daemonPath(), &fa, NULL, argv, envp) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
#endif
    int e = errno;
    close(in);
    close(out);
    if (pid < 0) alog("launch: spawn %s failed (errno %d)", nbt::daemonPath(), e);
    else {
        if (!readDaemonIdentity((int)pid, g_launchedDaemon))
            alog("launch: cannot verify spawned pid %d; state/control port must identify it", (int)pid);
        alog("launch: started %s pid %d (%d env overrides, output -> %s)", nbt::daemonPath(), (int)pid, nb, kDaemonLog);
    }
    return pid;
}

// ---- car gear -> daemon ---------------------------------------------------------------------------------------
// The value is published as text (JSON-like, e.g. {"gear":2}); the first integer is the gear code. Every change is
// logged with the raw text so the code for reverse can be confirmed on the car, written to /dev/shmem/nbt-aad-gear
// (the daemon reads it at start) and sent to a running daemon as "gear <n>".
int g_lastGear = -1000;

void sendToDaemon(const char* msg) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return;
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(kDaemonCtlPort);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendto(fd, msg, strlen(msg), 0, (struct sockaddr*)&a, sizeof(a));
    close(fd);
}

void viewStateChanged();
bool g_reverseDismissed = false;    // the driver left the reverse view for Android Auto: until the gear changes
bool onGearChanged(void* /*app*/, const bmw::BasicString<unsigned short>& value) {
    char text[160];
    size_t n = 0;
    const unsigned short* p = value.raw();
    while (p && p[n] && n < sizeof(text) - 1) { text[n] = (p[n] < 0x80) ? (char)p[n] : '?'; ++n; }
    text[n] = 0;
    int gear = -1;
    for (size_t i = 0; i < n; ++i) {
        if (text[i] >= '0' && text[i] <= '9') { gear = atoi(text + i); break; }
    }
    if (gear != g_lastGear) {
        alog("CDS %s = '%s' -> gear %d", kGearProperty, text, gear);
        g_lastGear = gear;
        g_reverseDismissed = false;
        viewStateChanged();
        FILE* f = fopen(kGearFile, "w");
        if (f) { fprintf(f, "gear %d\n", gear); fclose(f); }
        char msg[32];
        snprintf(msg, sizeof(msg), "gear %d", gear);
        sendToDaemon(msg);
    }
    return true;
}

// ---- phone calls (Fork F): iDrive may leave our held state for its own call screen, while the call is shown in
// Android Auto. CDS communication.callStatus0 / callStatus1 (one per phone line; names from libhmiremoting.so's
// property table). The value is UTF-16 text, car-verified as '{"callStatus":{"id":<line>,"state":<n>}}'; a line is
// "in a call" while "state" is not 0 (cds_parse.hpp). rhmiapp-10 and older read the first number instead, i.e. the
// line id, so callStatus1 (id 1) counted as a permanent call and the BACK / OPTIONS re-hold never fired.
const char* const kCallProps[2] = { "communication.callStatus0", "communication.callStatus1" };
bool g_callLine[2] = { false, false };
time_t g_callEnd = 0;          // when the last call ended

bool callActive() { return g_callLine[0] || g_callLine[1]; }

bool onCallStatus(int line, const bmw::BasicString<unsigned short>& value) {
    char text[200];
    size_t n = 0;
    const unsigned short* p = value.raw();
    while (p && p[n] && n < sizeof(text) - 1) { text[n] = (p[n] < 0x80) ? (char)p[n] : '?'; ++n; }
    text[n] = 0;
    bool active = nbt::cdsCallActive(text);
    bool was = callActive();
    g_callLine[line] = active;
    if (was && !callActive()) g_callEnd = time(NULL);
    alog("CDS %s = '%s' -> %s", kCallProps[line], text, active ? "in a call" : "idle");
    return true;
}
bool onCallStatus0(void*, const bmw::BasicString<unsigned short>& v) { return onCallStatus(0, v); }
bool onCallStatus1(void*, const bmw::BasicString<unsigned short>& v) { return onCallStatus(1, v); }

int g_lastPdc = -1000;
// The driver chose Android Auto while park assist was on: the daemon keeps it up until park assist ends ("[Park] Android
// Auto chosen during park assist: kept until it ends"), so park assist does not own the screen for the app either until
// PDCStatus changes. Without this, PDCStatus staying 1 for 47 s after reversing made the safety button "during park
// assist: left to that logic" and Android Auto stayed over the safety menu (car 2026-11-05).
bool g_pdcDismissed = false;
// Camera screen (rhmiapp-46): the iDrive context of a camera view (NBT_AA_CAMERA_CTX, default 692,1023) is up. Counted
// with park assist everywhere below, so nothing re-holds over the camera and Android Auto stepping aside for it does not
// send iDrive to its main menu (which would close the camera). Dismissed like park assist when the driver picks the
// Android Auto entry over it.
int g_cameraCtx = 0;              // the camera context that is up, 0 = none
bool g_cameraDismissed = false;
bool cameraOwnsScreen() { return g_cameraCtx > 0 && !g_cameraDismissed; }
bool reverseOwnsScreen() { return g_lastGear == kReverseGear && !g_reverseDismissed; }
// Any of the three: Android Auto stays away and nothing is held over the view.
bool pdcOwnsScreen() { return reverseOwnsScreen() || (g_lastPdc == kPdcActive && !g_pdcDismissed) || cameraOwnsScreen(); }
nbt::ViewLeft g_viewLeft;         // BACK out of such a view
void viewStateChanged() { g_viewLeft.onState(pdcOwnsScreen(), g_cameraCtx > 0); }

bool onPdcChanged(void* /*app*/, const bmw::BasicString<unsigned short>& value) {
    char text[160];
    size_t n = 0;
    const unsigned short* p = value.raw();
    while (p && p[n] && n < sizeof(text) - 1) { text[n] = (p[n] < 0x80) ? (char)p[n] : '?'; ++n; }
    text[n] = 0;
    int pdc = -1;
    for (size_t i = 0; i < n; ++i) {
        if (text[i] >= '0' && text[i] <= '9') { pdc = atoi(text + i); break; }
    }
    if (pdc != g_lastPdc) {
        alog("CDS %s = '%s' -> pdc %d", kPdcProperty, text, pdc);
        g_lastPdc = pdc;
        g_pdcDismissed = false;                          // park assist starts or ends: a new episode
        viewStateChanged();
        FILE* f = fopen(kPdcFile, "w");
        if (f) { fprintf(f, "pdc %d\n", pdc); fclose(f); }
        char msg[32];
        snprintf(msg, sizeof(msg), "pdc %d", pdc);
        sendToDaemon(msg);
    }
    return true;
}

nbt::CdsTunerMerge g_tunerMerge;
std::string g_tunerSent;

void publishTuner() {
    if (!g_tunerMerge.hasSource()) return;
    nbt::CdsTuner t = g_tunerMerge.current();
    std::string record = nbt::cdsTunerRecord(t);
    if (record == g_tunerSent) return;
    g_tunerSent = record;
    alog("CDS tuner -> src %s play %s sid %u station '%s' title '%s' artist '%s'",
         t.src.empty() ? "-" : t.src.c_str(), t.play.empty() ? "-" : t.play.c_str(), (unsigned)t.sid,
         t.station.c_str(), t.title.c_str(), t.artist.c_str());
    FILE* f = fopen(kTunerFile, "w");
    if (f) { fputs(record.c_str(), f); fclose(f); }
    sendToDaemon(record.c_str());
}

bool onTunerSource(void* /*app*/, const bmw::BasicString<unsigned short>& value) {
    nbt::cdsTunerSource(g_tunerMerge, nbt::cdsUtf8(value.raw()).c_str());
    publishTuner();
    return true;
}

bool onTunerMeta(void* /*app*/, const bmw::BasicString<unsigned short>& value) {
    nbt::cdsTunerMeta(g_tunerMerge, nbt::cdsUtf8(value.raw()).c_str());
    publishTuner();
    return true;
}

// Every "show" goes through here: the daemon takes it as the driver choosing Android Auto, over park assist too.
// fromView: iDrive itself went back from the reverse / camera / park-assist view to our page, so over reverse as well.
void sendShow(bool fromView = false) {
    if (fromView && g_lastGear == kReverseGear) g_reverseDismissed = true;
    if (cameraOwnsScreen()) {
        g_cameraDismissed = true;
        alog("camera: Android Auto chosen over iDrive's camera view (context %d): kept until that view closes", g_cameraCtx);
    }
    if (g_lastPdc == kPdcActive && !g_pdcDismissed) {
        g_pdcDismissed = true;
        alog("park assist on: Android Auto chosen over it, so iDrive screens make it step aside again until park assist ends");
    }
    viewStateChanged();
    sendToDaemon(fromView ? "show view" : "show");
}

int g_lastDayNight = -1000;

bool onDayNightChanged(void* /*app*/, const bmw::BasicString<unsigned short>& value) {
    char text[160];
    size_t n = 0;
    const unsigned short* p = value.raw();
    while (p && p[n] && n < sizeof(text) - 1) { text[n] = (p[n] < 0x80) ? (char)p[n] : '?'; ++n; }
    text[n] = 0;
    int v = nbt::cdsIntField(text, "dayNightChangeOver", -1);
    if (v != g_lastDayNight) {
        alog("CDS %s = '%s' -> %d (1 day, 2 night, 0 no change, 3 invalid)", kDayNightProperty, text, v);
        g_lastDayNight = v;
        FILE* f = fopen(kDayNightFile, "w");
        if (f) { fprintf(f, "daynight %d\n", v); fclose(f); }
        char msg[32];
        snprintf(msg, sizeof(msg), "daynight %d", v);
        sendToDaemon(msg);
    }
    return true;
}

// The app reads CDS; the drawing thread reads the last successful value, even after an AA restart.
const char* const kVehicleLanguageProperty = "vehicle.language";

bool writeDisplayPreference(const char* setting, const char* nextName, const char* value) {
    nbt::makeDataDir();
    const nbt::FilePath next = nbt::dataFile(nextName);
    FILE* file = fopen(next.c_str(), "w");
    if (!file) return false;
    bool saved = fprintf(file, "%s\n", value) > 0;
    if (fclose(file) != 0) saved = false;
    if (saved && rename(next.c_str(), nbt::dataFile(setting).c_str()) == 0) return true;
    unlink(next.c_str());
    return false;
}

bool onVehicleLanguageChanged(void*, const bmw::BasicString<unsigned short>& value) {
    char text[80];
    size_t n = 0;
    const unsigned short* p = value.raw();
    while (p && p[n] && n < sizeof(text) - 1) { text[n] = p[n] < 0x80 ? (char)p[n] : '?'; ++n; }
    text[n] = 0;
    const int language = nbt::cdsIntField(text, "language", -1);
    if (language <= 0 || language >= 255) return true;
    static int last = 0;
    if (language == last) return true;
    char newCode[12], oldCode[12];
    snprintf(newCode, sizeof(newCode), "%d", language);
    nbt::flagText(nbt::kIdriveLanguageFile, oldCode, sizeof(oldCode));
    if (strcmp(newCode, oldCode) != 0 && !writeDisplayPreference(nbt::kIdriveLanguageFile, "idrive-language.next", newCode)) {
        alog("CDS %s: cannot save language %d", kVehicleLanguageProperty, language);
        return true;
    }
    last = language;
    alog("CDS %s -> %d", kVehicleLanguageProperty, language);
    return true;
}

// ---- driving mode -> daemon (rhmiapp-21) -----------------------------------------------------------------------------
int g_lastDriveMode[2] = { -1000, -1000 };
time_t g_driveModeChange = 0;     // last change between two valid modes: the daemon may be stepping aside for it
long g_driveModeSubAt = -1;       // monotonic s when the CDS handlers were registered

long monoSec() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long)ts.tv_sec;
}

bool driveModeOn() { return nbt::flagSet(kDriveModeFlag); }

bool onDriveMode(int prop, const bmw::BasicString<unsigned short>& value) {
    char text[160];
    size_t n = 0;
    const unsigned short* p = value.raw();
    while (p && p[n] && n < sizeof(text) - 1) { text[n] = (p[n] < 0x80) ? (char)p[n] : '?'; ++n; }
    text[n] = 0;
    int v = nbt::cdsIntField(text, "mode", -1);
    if (v == g_lastDriveMode[prop]) return true;
    const int invalid = prop == 1 ? 63 : 15;
    int was = g_lastDriveMode[prop];
    alog("CDS %s = '%s' -> mode %d%s", kDriveModeProps[prop], text, v, v == invalid || v < 0 ? " (not valid)" : "");
    // The previous value goes to the daemon too: it starts after we got the current mode at subscription and would
    // otherwise take the first change as its baseline. Fallback in case a variant sends no value on subscribing: a
    // first value well after subscribing is the driver changing mode (-2).
    int prev = was >= 0 ? was : -1;
    if (was < 0 && v >= 0 && v != invalid && g_driveModeSubAt >= 0 && monoSec() - g_driveModeSubAt >= 5) {
        prev = -2;
        alog("CDS %s: first value %lds after subscribing: a change of mode", kDriveModeProps[prop],
             monoSec() - g_driveModeSubAt);
    }
    if ((was >= 0 && was != invalid && v >= 0 && v != invalid) || prev == -2) g_driveModeChange = time(NULL);
    g_lastDriveMode[prop] = v;
    char msg[40];
    snprintf(msg, sizeof(msg), "drivemode %d %d %d", prop, v, prev);
    sendToDaemon(msg);
    return true;
}
bool onDriveMode0(void*, const bmw::BasicString<unsigned short>& v) { return onDriveMode(0, v); }
bool onDriveMode1(void*, const bmw::BasicString<unsigned short>& v) { return onDriveMode(1, v); }

// ---- "Show iDrive warnings" (rhmiapp-32) and DSC -> daemon ----------------------------------------------------------
bool warningsOn() { return nbt::flagSet(kWarnFlag); }

// {"graphicalContext":{"visibleContext":13,"focusIndex":0,"listIndex":-1,"widgetType":"list","menuTitle":"..."}}
void jsonStr(const char* json, const char* key, char* out, size_t n) {
    out[0] = 0;
    const char* p = strstr(json, key);
    if (!p) return;
    p = strchr(p, ':');
    if (!p) return;
    ++p;
    while (*p == ' ' || *p == '\t') ++p;
    if (*p != '"') return;
    ++p;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < n) out[i++] = *p++;
    out[i] = 0;
}

int g_lastDsc = -1000;
time_t g_dscChange = 0;        // last DSC/DTC change: the driver pressed the button (counts as driver input)

// CDS driving.DSCActive -> "dsc <n> <prev>": the daemon steps aside for iDrive's own DSC/DTC display for a few
// seconds and comes back, exactly like a driving-mode change. Gated by the same "Show driving mode changes" box,
// because that is the popup family the driver asked to see.
bool onDscChanged(void* /*app*/, const bmw::BasicString<unsigned short>& value) {
    char text[160];
    size_t n = 0;
    const unsigned short* p = value.raw();
    while (p && p[n] && n < sizeof(text) - 1) { text[n] = (p[n] < 0x80) ? (char)p[n] : '?'; ++n; }
    text[n] = 0;
    int v = nbt::cdsIntField(text, "DSCActive", -1);
    if (v < 0) {                                       // a variant may publish a bare number
        for (size_t i = 0; i < n; ++i) {
            if (text[i] >= '0' && text[i] <= '9') { v = atoi(text + i); break; }
        }
    }
    if (v == g_lastDsc) return true;
    const int was = g_lastDsc;
    g_lastDsc = v;
    if (was != -1000) g_dscChange = time(NULL);
    alog("CDS %s = '%s' -> %d%s", kDscProperty, text, v, was == -1000 ? " (initial)" : "");
    // 15 = not valid (CCdsPropertyDSCStatus::onStatus maps 5 real states, anything else to 15): like the driving-mode
    // filter, a change to or from it is the signal coming and going, not the driver pressing DSC/DTC.
    if (was == -1000 || was < 0 || v < 0 || was == 15 || v == 15 || !driveModeOn()) return true;
    char msg[40];
    snprintf(msg, sizeof(msg), "dsc %d %d", v, was);
    sendToDaemon(msg);
    return true;
}

// bmw::Runnable stand-in (vtable: D1, D0, run): posted once to subscribe on the app thread, like SecurityMenu does
// ~1 s after onInit. Static object, so the destructor slots are no-ops.
struct GearRunnable { void** vptr; };
GearRunnable g_gearRunnable;
void* g_runVtbl[5];
bmw::PluginApp* g_runApp = NULL;

void runnableNoop(void*) {}

bool holdEnabled();
bool onGraphicalContext(void*, const bmw::BasicString<unsigned short>&);

void runnableRun(void* /*self*/) {
    if (!g_runApp) return;
    {
        bmw::BasicString<char> prop(kVehicleLanguageProperty);
        bmw::CdsDelegate d;
        d.object = g_runApp;
        d.stub = &onVehicleLanguageChanged;
        g_runApp->cdsAddPropertyChangedEventHandler(prop, 0, d);
        // Request the current value once. The subscription also works on framework builds without this export.
        typedef void (*GetCdsProperty)(bmw::PluginApp*, bmw::BasicString<char>&, const bmw::CdsDelegate&);
        GetCdsProperty get = reinterpret_cast<GetCdsProperty>(dlsym(RTLD_DEFAULT,
            "_ZN3bmw9PluginApp19cdsGetPropertyAsyncERNS_11BasicStringIcEERKNS_8DelegateIbRKNS1_ItEEvvvEE"));
        if (get) get(g_runApp, prop, d);
    }
    if (!fileExists(nbt::appFile("gear.disable").c_str())) {
        bmw::BasicString<char> prop(kGearProperty);
        bmw::CdsDelegate d;
        d.object = g_runApp;
        d.stub = &onGearChanged;
        g_runApp->cdsAddPropertyChangedEventHandler(prop, 0, d);
        alog("CDS handler for %s registered", kGearProperty);
    }
    {
        bmw::BasicString<char> pprop(kPdcProperty);
        bmw::CdsDelegate pd;
        pd.object = g_runApp;
        pd.stub = &onPdcChanged;
        g_runApp->cdsAddPropertyChangedEventHandler(pprop, 0, pd);
        alog("CDS handler for %s registered", kPdcProperty);
    }
    {
        bmw::BasicString<char> dprop(kDayNightProperty);
        bmw::CdsDelegate dd;
        dd.object = g_runApp;
        dd.stub = &onDayNightChanged;
        g_runApp->cdsAddPropertyChangedEventHandler(dprop, 0, dd);
        alog("CDS handler for %s registered", kDayNightProperty);
    }
    for (int i = 0; i < 2; ++i) {                        // both: only the one the car's variant codes ever reports
        bmw::BasicString<char> prop(kDriveModeProps[i]);
        bmw::CdsDelegate d;
        d.object = g_runApp;
        d.stub = i == 0 ? &onDriveMode0 : &onDriveMode1;
        g_runApp->cdsAddPropertyChangedEventHandler(prop, 0, d);
        alog("CDS handler for %s registered", kDriveModeProps[i]);
    }
    g_driveModeSubAt = monoSec();
    {
        bmw::BasicString<char> prop(kGctxProperty);
        bmw::CdsDelegate d;
        d.object = g_runApp;
        d.stub = &onGraphicalContext;
        g_runApp->cdsAddPropertyChangedEventHandler(prop, 0, d);
        alog("CDS handler for %s registered%s", kGctxProperty, warningsOn() ? " (Show iDrive warnings is on)" : "");
    }
    {
        bmw::BasicString<char> prop(kDscProperty);
        bmw::CdsDelegate d;
        d.object = g_runApp;
        d.stub = &onDscChanged;
        g_runApp->cdsAddPropertyChangedEventHandler(prop, 0, d);
        alog("CDS handler for %s registered", kDscProperty);
    }
    if (holdEnabled()) {                                 // CDS handlers are keyed by property name
        for (int i = 0; i < 2; ++i) {
            bmw::BasicString<char> prop(kCallProps[i]);
            bmw::CdsDelegate d;
            d.object = g_runApp;
            d.stub = i == 0 ? &onCallStatus0 : &onCallStatus1;
            g_runApp->cdsAddPropertyChangedEventHandler(prop, 0, d);
            alog("CDS handler for %s registered", kCallProps[i]);
        }
    }
    for (int i = 0; i < 2; ++i) {
        bmw::BasicString<char> prop(kTunerProps[i]);
        bmw::CdsDelegate d;
        d.object = g_runApp;
        d.stub = i == 0 ? &onTunerSource : &onTunerMeta;
        g_runApp->cdsAddPropertyChangedEventHandler(prop, 0, d);
        alog("CDS handler for %s registered", kTunerProps[i]);
    }
}

void subscribeGear(bmw::PluginApp* app) {
    void** base = reinterpret_cast<void**>(dlsym(RTLD_DEFAULT, "_ZTVN3bmw8RunnableE"));
    if (base) memcpy(g_runVtbl, base, sizeof(g_runVtbl));   // keep offset-to-top + typeinfo of bmw::Runnable
    else { g_runVtbl[0] = NULL; g_runVtbl[1] = NULL; }
    g_runVtbl[2] = reinterpret_cast<void*>(&runnableNoop);
    g_runVtbl[3] = reinterpret_cast<void*>(&runnableNoop);
    g_runVtbl[4] = reinterpret_cast<void*>(&runnableRun);
    g_gearRunnable.vptr = g_runVtbl + 2;
    g_runApp = app;
    app->post(reinterpret_cast<bmw::Runnable*>(&g_gearRunnable), 1500);
    alog("gear subscription posted (Runnable vtable %s)", base ? "from libCoreFramework" : "built locally");
}

// ---- daemon state -> entry text, menu rows, stop / restart, return to the main menu ---------------------------------
// Polled on the app thread (a self-reposting Runnable, like the gear subscription). nbt-aad writes
// "<idle|connecting|connected> <pid> [overlay]" to /dev/shmem/nbt-aad-state; a file left behind by a daemon that is no
// longer running counts as idle.
GearRunnable g_statusRunnable;
void* g_statusVtbl[5];
unsigned g_shownText = kTextDefault;
unsigned g_shownRow = kTextStart;

struct DaemonState {
    char state[24];     // idle | connecting | connected
    int pid;            // > 0 and alive, else 0
    int overlay;        // 1 = Android Auto on screen, knob goes to the phone; 2 = same, BACK held (v1.8.26+);
                        // 3 = same, MENU / COM / MEDIA / NAV / MAP just went to the phone (v1.8.29+ / v1.8.34+): re-hold;
                        // 4 = same, another car control in the last 3 s; 5 = same, only the knob turned / pushed (v1.9.19+)
    bool favouritePeek; // optional fourth field: temporarily reveal the native favourite preview
    uint32_t srcBuildMs; // optional sixth field (v1.9.124+): nbt-aad's last audio source build, nowMs() clock; 0 = none
    DaemonIdentity identity; // verified executable + kernel start time, never inferred from the UDP port
    int keyHook;        // optional seventh field (key_hook.hpp): 0 off, 1 log only, 2 block, +8 bench (no phone needed),
                        // +32 untested firmware allowed
};

bool pidAlive(int pid) {
    if (pid <= 0) return false;
    if (kill((pid_t)pid, 0) == 0) return true;
    return errno == EPERM;                               // exists, just not ours to signal
}

// Independent of the state file: a running nbt-aad answers "ping" on UDP 127.0.0.1:52790.
// Probing with bind() stole that port when the state file was read in the same instant the daemon
// rewrote it, so the menu then started a second daemon.
//
// Never wait here by default (#364). Every iDrive plugin's callbacks run on one shared pool of bmw::Looper threads
// (libCoreFramework Dispatcher, prio 11, above the HMI main thread). The old 200 ms select() ran on that pool on every
// 1 s status poll whenever the state file was missing (nbt-aad not started), and on every hmi.graphicalContext
// change. With another plugin busy on the same pool (iDriveDeck ShiftDeck/BoostDeck) HmiMain3D froze within ~15 s
// (G30, 2026-11-26; the same apps without this plugin did not). Now one persistent non-blocking socket: each call
// collects the pongs to earlier pings, sends a new ping and answers from the last pong (< 3 s old).
// wait = true keeps the old 200 ms answer for one-off driver actions (Start / Stop / entry button / autostart).
uint32_t nowMs();
bool controlPortBusy(bool wait = false) {
    static int s_fd = -1;
    static uint32_t s_pongMs = 0;                        // nowMs() of the last pong; 0 = never
    if (s_fd < 0) {
        s_fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (s_fd < 0) return false;
        fcntl(s_fd, F_SETFD, FD_CLOEXEC);                // not into nbt-aad / lm children (#341)
        fcntl(s_fd, F_SETFL, fcntl(s_fd, F_GETFL) | O_NONBLOCK);
    }
    char buf[8];
    ssize_t n;
    while ((n = recv(s_fd, buf, sizeof(buf), 0)) >= 0)  // non-blocking: answers to earlier pings
        if (n >= 4 && memcmp(buf, "pong", 4) == 0) s_pongMs = nowMs() | 1;
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(kDaemonCtlPort);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (sendto(s_fd, "ping", 4, 0, (struct sockaddr*)&a, sizeof(a)) == 4 && wait) {
        fd_set rf;
        FD_ZERO(&rf);
        FD_SET(s_fd, &rf);
        struct timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 200000;
        if (select(s_fd + 1, &rf, NULL, NULL, &tv) > 0)
            while ((n = recv(s_fd, buf, sizeof(buf), 0)) >= 0)
                if (n >= 4 && memcmp(buf, "pong", 4) == 0) return (s_pongMs = nowMs() | 1), true;
        return false;
    }
    return s_pongMs && (uint32_t)(nowMs() - s_pongMs) < 3000u;
}

// Is anything bound to the daemon's control port right now? Non-blocking and side-effect free: nbt-aad binds
// 127.0.0.1:52790 (without SO_REUSEADDR) in ctlClaimOrForward() before it touches the screen, so a bind that
// succeeds here means no daemon holds the port. The probe socket is closed immediately and never receives, so it
// cannot take a pong away from a running daemon. Only an explicit EADDRINUSE counts as "taken"; any other error
// says nothing about the daemon, so it must not be read as an exit (#401 review F2).
bool controlPortBound() {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return true;                             // cannot tell: assume alive
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(kDaemonCtlPort);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bool taken = bind(fd, (struct sockaddr*)&a, sizeof(a)) != 0 && errno == EADDRINUSE;
    close(fd);
    return taken;
}

// pid > 0: verified daemon. pid == -1: alive/control-port busy, but identity cannot currently authorize signals.
// fresh = true: wait up to 200 ms for the control-port answer (driver actions only; see controlPortBusy).
DaemonState readDaemonState(bool fresh = false) {
    DaemonState d;
    strcpy(d.state, "idle");
    d.pid = 0;
    d.overlay = 0;
    d.favouritePeek = false;
    d.srcBuildMs = 0;
    d.keyHook = 0;
    d.identity.pid = 0;
    d.identity.started = 0;
    FILE* f = fopen(kStateFile, "r");
    if (f) {
        char st[24] = "";
        int pid = 0, ov = 0, favourite = 0;
        unsigned mask = 0, srcBuild = 0;
        int keyHook = 0;
        int n = fscanf(f, "%23s %d %d %d %u %u %d", st, &pid, &ov, &favourite, &mask, &srcBuild, &keyHook);
        fclose(f);
        if (n >= 2 && readDaemonIdentity(pid, d.identity)) {
            strcpy(d.state, st);
            d.pid = pid;
            d.overlay = (n >= 3) ? ov : 0;
            d.favouritePeek = n >= 4 && favourite == 1;
            d.srcBuildMs = n >= 6 ? (uint32_t)srcBuild : 0u;
            d.keyHook = n >= 7 ? keyHook : 0;
            return d;
        }
    }
    if (launchedDaemonAlive(d.identity)) {
        strcpy(d.state, "starting");
        d.pid = (int)d.identity.pid;
        return d;
    }
    if (g_launchedDaemon.pid > 1) {                     // alive spawn, temporarily unreadable: do not launch a duplicate
        strcpy(d.state, "starting");
        d.pid = -1;
        d.identity.pid = 0;
        d.identity.started = 0;
        return d;
    }
    if (controlPortBusy(fresh)) {
        static bool s_logged = false;
        if (!s_logged) { alog("nbt-aad is running but %s is missing or stale (old daemon build?)", kStateFile); s_logged = true; }
        strcpy(d.state, "running");
        d.pid = -1;
    }
    return d;
}

bool g_focusKnown = false;     // a focus notification for our menu arrived at least once
bool g_menuFocused = false;    // focus notification of hmiState 10 (the menu itself)
bool g_settingsFocused = false; // focus notification of hmiState 14 (the Settings page under it, rhmiapp-39)
bool g_colourFocused = false;
// "The driver is in our own UI" (menu or its Settings page). Used by the hold: coming back to either is not a car
// screen taking over. g_menuFocused alone stays the answer to "is the menu itself on top", which is what the
// connected-after-Start return to the main menu tests (a driver reading Settings must not be pulled out of it).
bool inOurMenu() { return g_menuFocused || g_settingsFocused || g_colourFocused; }
bool g_wantHome = false;       // Start was pressed: return to the main menu once the phone is connected
bool g_entryStart = false;     // the Open Android Auto entry started nbt-aad: show it on connect if our menu is on top
pid_t g_autostartPid = 0;     // automatic launch waiting for its first projection handoff
unsigned g_autostartMenuTries = 0;
time_t g_startTime = 0;
char g_prevState[24] = "idle";
// Stop / restart in progress.
pid_t g_stopPid = 0;
time_t g_stopTime = 0;
int g_stopStage = 0;           // 0 quit sent, 1 SIGTERM sent, 2 SIGKILL sent
bool g_restartAfterStop = false;
// Unverified pid (g_stopPid < 0): exit has to be proven by the control port instead of by pidAlive().
bool g_stopSawPort = false;    // the daemon held UDP 52790 during this stop (so "port free" really means gone)
time_t g_stopSilentSince = 0;  // first poll that saw the port free; 0 = it answered on the last poll

// Where to go once connected: NBT_MENU_RETURN in nbt-aad.env = home (default) | media | off.
unsigned menuReturnEvent() {
    FILE* f = openDaemonEnv();
    if (!f) return kEvGoHome;
    char line[160];
    unsigned ev = kEvGoHome;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "NBT_MENU_RETURN=", 16) != 0) continue;
        const char* v = line + 16;
        if (!strncmp(v, "media", 5)) ev = kEvGoMediaList;
        else if (!strncmp(v, "off", 3) || v[0] == '0') ev = 0;
        else ev = kEvGoHome;
    }
    fclose(f);
    return ev;
}

bool envFlagOn(const char* name, bool def) {
    FILE* f = openDaemonEnv();
    if (!f) return def;
    char line[160];
    size_t n = strlen(name);
    bool v = def;
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, name, n) != 0 || line[n] != '=') continue;
        const char* p = line + n + 1;
        v = !(p[0] == '0' || !strncmp(p, "off", 3) || !strncmp(p, "no", 2) || !strncmp(p, "false", 5));
    }
    fclose(f);
    return v;
}

// ---- screen exclusivity (kAaState) ----------------------------------------------------------------------------------
int  g_holdOn = -1;            // NBT_AA_HOLD, read once
bool g_aaVisible = false;      // iDrive reports our state 13 visible / focused
bool g_aaFocused = false;
volatile int g_aaBlankPage = 0;   // visible and focused; the key hook reads it on iDrive's MOST thread
uint32_t g_aaFocusLostMs = 0;  // nowMs() when state 13 last lost the focus
bool g_holding = false;        // we put iDrive on state 13 for the current Android Auto overlay
bool g_hideSent = false;       // we asked the daemon to step aside (a hard key took iDrive elsewhere)
int  g_prevOverlay = 0;
time_t g_holdTime = 0;         // when event 52 was last fired
int  g_holdTries = 0;          // fired without iDrive showing the state yet (it refuses > 10 while we are not active)
bool g_aaSeen = false;         // state 13 was shown since we last fired event 52
bool g_holdGaveUp = false;
bool g_popupAside = false;     // stepped aside for an iDrive context (warning/camera/...): stays aside, no re-hold
nbt::OverlayWatch g_ow;        // "Show iDrive warnings": hmi.graphicalContext -> step aside / come back (overlay_watch.hpp)
bool driverInputNow(const DaemonState& d);
bool knobInputNow(const DaemonState& d);

uint32_t nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000);
}

// NBT_AA_WARN_IGNORE=20,1856 in nbt-aad.env: iDrive contexts that never make Android Auto step aside (screens Android
// Auto already shows itself: messages, calls, now playing, traffic...). Read once. 523 and 1325 are always on it.
void owInit() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    for (unsigned i = 0; i < sizeof(nbt::kRadioFollowCtx) / sizeof(nbt::kRadioFollowCtx[0]); ++i)
        g_ow.addIgnore(nbt::kRadioFollowCtx[i]);
    FILE* f = openDaemonEnv();
    char line[160];
    char list[160] = "";
    while (f && fgets(line, sizeof(line), f)) {
        if (strncmp(line, "NBT_AA_WARN_IGNORE=", 19) == 0) snprintf(list, sizeof(list), "%s", line + 19);
    }
    if (f) fclose(f);
    for (char* p = list; *p;) {
        char* e = 0;
        long v = strtol(p, &e, 10);
        if (e == p) { ++p; continue; }
        if (v > 0) g_ow.addIgnore((int)v);
        p = e;
    }
    list[strcspn(list, "\r\n")] = 0;
    alog("warnings: iDrive screens that come up on their own over Android Auto make it step aside until they close; "
         "never for the radio pages 523,1325%s%s", list[0] ? " or contexts " : "", list);
}

// ---- radio page raised by an AF switch (#234), iDrive notices that come and go (#426) ----------------------------
// Put iDrive straight back on state 13. CDS reports the page just before state 13 loses the focus, so if it still has
// it, onAaFocus() does the re-hold.
void fireHold(bmw::PluginApp* app, const char* why);
nbt::RadioRehold g_radioRehold;
nbt::MenuLeave g_menuLeave;     // MENU opened iDrive's main menu (menu-idrive on): no re-hold while nbt-aad minimizes
bool menuIdriveOn();
uint32_t g_radioPendingMs = 0;
int g_radioPendingVc = 0;
uint32_t g_keepSeenMs = 0;     // the last hmi.graphicalContext was a radio page / kept notice, at this time (0 = not)
int g_keepSeenVc = 0;
// The last iDrive screen that is not one of our states, with its own time: the warnings-off car-screen rules decide on
// the status poll 2-3 s later and need to know when the screen came up (our own audio source build, #466).
uint32_t g_screenMs = 0;
int g_screenVc = 0;
uint32_t g_ownTriedMs = 0;     // the screen state 13 was already put back for (#466); 0 = none
int g_ownTriedVc = 0;

// NBT_AA_CAR_KEEP (see nbt::KeepList): read once from nbt-aad.env.
const nbt::KeepList& carKeep() {
    static nbt::KeepList s_keep;
    static bool s_done = false;
    if (!s_done) {
        s_done = true;
        FILE* f = openDaemonEnv();
        char line[160];
        bool set = false;
        char list[160] = "";
        while (f && fgets(line, sizeof(line), f)) {
            if (strncmp(line, "NBT_AA_CAR_KEEP=", 16) == 0) { set = true; snprintf(list, sizeof(list), "%s", line + 16); }
        }
        if (f) fclose(f);
        list[strcspn(list, "\r\n")] = 0;
        if (set) s_keep.parse(list);
        char ids[96] = "";
        for (int i = 0; i < s_keep.size(); ++i) {
            size_t k = strlen(ids);
            snprintf(ids + k, sizeof(ids) - k, "%s%d", i ? "," : "", s_keep.at(i));
        }
        alog("car screen: iDrive notices that come and go by themselves keep Android Auto on screen: %s%s",
             ids[0] ? ids : "none", set ? " (NBT_AA_CAR_KEEP)" : "");
    }
    return s_keep;
}

const char* keepKind(int vc) { return nbt::radioFollowPage(vc, "") ? "radio page" : "notice"; }

bool radioReholdOk(const DaemonState& d) {
    return g_runApp && g_holding && !g_popupAside && !callActive() && !pdcOwnsScreen() &&
           d.pid > 0 && d.overlay && !d.favouritePeek && !strcmp(d.state, "connected");
}

// False when the guard refused (more than kMax in kWindowMs): the status poll's usual rules decide then.
bool reholdOverRadio(int vc) {
    if (!g_radioRehold.allow(nowMs())) {
        static uint32_t s_logged = 0;
        if (!s_logged || (uint32_t)(nowMs() - s_logged) > 30000u) {
            s_logged = nowMs();
            alog("hold: iDrive raised %s %d more than %d times in %u s: leaving it to the status poll", keepKind(vc), vc,
                 nbt::RadioRehold::kMax, (unsigned)(nbt::RadioRehold::kWindowMs / 1000));
        }
        return false;
    }
    char why[112];
    if (nbt::radioFollowPage(vc, ""))
        snprintf(why, sizeof(why), "iDrive raised its radio page %d by itself (station follow): Android Auto keeps the "
                 "screen", vc);
    else
        snprintf(why, sizeof(why), "iDrive raised its notice %d by itself: Android Auto keeps the screen", vc);
    g_holdTries = 0;
    fireHold(g_runApp, why);
    return true;
}

void onRadioPage(int vc, const char* widget, const DaemonState& d, bool input) {
    g_radioPendingMs = 0;
    if (g_ow.addIgnore(vc))
        alog("warnings: iDrive %s %d ('%s') never makes Android Auto step aside (%s)", keepKind(vc), vc, widget,
             nbt::radioFollowPage(vc, "") ? "station follow" : "NBT_AA_CAR_KEEP");
    if (input || !radioReholdOk(d)) return;
    if (g_aaFocused) {
        g_radioPendingMs = nowMs();
        if (!g_radioPendingMs) g_radioPendingMs = 1;
        g_radioPendingVc = vc;
        return;
    }
    reholdOverRadio(vc);
}

// hmi.graphicalContext: the visible iDrive context. Always logged - that is how the ids for Check Control, the camera
// views and the safety menus get learned - but it only acts with "Show iDrive warnings" ticked: see overlay_watch.hpp.
// (rhmiapp-32..35 acted only on widgets named *popup* while state 13 was visible; Check Control is
// LT_ScrollLabel_CCM_Details, so it waited ~25 s for another path - F31 bench, 2026-11-05.)
// Camera views (rhmiapp-46): whatever the checkboxes, a camera context makes the daemon step aside ("camera <ctx>", like
// park assist) and the next other context brings Android Auto back ("camera 0"). A widgetless, untitled context that
// is not in the list is logged as a candidate, so a car whose camera uses another id shows it in one capture.
void onCameraContext(int vc, const char* widget, const char* title) {
    static int s_list[16];
    static int s_n = -1;
    if (s_n < 0) {
        FILE* f = openDaemonEnv();
        char line[160];
        char list[160] = "";
        while (f && fgets(line, sizeof(line), f)) {
            if (strncmp(line, "NBT_AA_CAMERA_CTX=", 18) == 0) snprintf(list, sizeof(list), "%s", line + 18);
        }
        if (f) fclose(f);
        list[strcspn(list, "\r\n")] = 0;
        s_n = nbt::parseCameraContexts(list, s_list, 16);
        char shown[96] = "";
        for (int i = 0; i < s_n; ++i) {
            size_t l = strlen(shown);
            snprintf(shown + l, sizeof(shown) - l, "%s%d", i ? "," : "", s_list[i]);
        }
        alog("camera: iDrive contexts %s are camera views: Android Auto steps aside for them and comes back after%s",
             shown, list[0] ? " (NBT_AA_CAMERA_CTX)" : " (default; NBT_AA_CAMERA_CTX in nbt-aad.env changes it)");
    }
    if (vc <= 0) return;
    const bool cam = nbt::isCameraContext(vc, s_list, s_n);
    if (cam && g_cameraCtx != vc) {
        const bool was = g_cameraCtx > 0;
        g_cameraCtx = vc;
        if (!was) g_cameraDismissed = false;             // a new camera episode
        alog("camera: iDrive camera view (context %d) is up: Android Auto steps aside until it closes", vc);
        char msg[32];
        snprintf(msg, sizeof(msg), "camera %d", vc);
        sendToDaemon(msg);
        viewStateChanged();
    } else if (!cam && g_cameraCtx > 0) {
        alog("camera: iDrive left the camera view (context %d -> %d): Android Auto comes back%s", g_cameraCtx, vc,
             g_cameraDismissed ? " (it was already chosen over the camera)" : "");
        g_cameraCtx = 0;
        g_cameraDismissed = false;
        sendToDaemon("camera 0");
        viewStateChanged();
    } else if (!cam && !title[0] && !strcmp(widget, "GFXIDENTIFIER_INVALID") && vc < 50000 && vc != 3 &&
               g_aaVisible) {
        alog("camera: context %d (no widget, no title) came up over Android Auto: if this was a camera view, add it to "
             "NBT_AA_CAMERA_CTX in nbt-aad.env", vc);
    }
}

int g_lastVc = -1000;              // the last reported context; an equal report is not news
bool onGraphicalContextBody(const bmw::BasicString<unsigned short>& value);
bool onGraphicalContext(void*, const bmw::BasicString<unsigned short>& value) {
    const uint32_t t0 = nowMs();
    bool r = onGraphicalContextBody(value);
    const uint32_t dt = nowMs() - t0;
    if (dt > 20) alog("slow %s handler: %u ms", kGctxProperty, dt);
    return r;
}

bool onGraphicalContextBody(const bmw::BasicString<unsigned short>& value) {
    char text[300];
    size_t n = 0;
    const unsigned short* p = value.raw();
    while (p && p[n] && n < sizeof(text) - 1) { text[n] = (p[n] < 0x80) ? (char)p[n] : '?'; ++n; }
    text[n] = 0;
    const int vc = nbt::cdsIntField(text, "visibleContext", -1);
    g_menuLeave.onContext(vc, nowMs());                  // before the de-duplication: every report counts
    char widget[48], title[80];
    jsonStr(text, "widgetType", widget, sizeof(widget));
    jsonStr(text, "menuTitle", title, sizeof(title));
    static char s_lastWidget[48] = "";
    if (vc == g_lastVc && !strcmp(widget, s_lastWidget)) return true;
    g_lastVc = vc;
    snprintf(s_lastWidget, sizeof(s_lastWidget), "%s", widget);
    alog("CDS %s: visibleContext %d widget '%s' title '%s'%s", kGctxProperty, vc, widget, title,
         warningsOn() ? "" : " (Show iDrive warnings is off)");
    FILE* f = fopen(kGctxFile, "w");
    if (f) { fprintf(f, "vc %d\n%s\n", vc, text); fclose(f); }
    onCameraContext(vc, widget, title);
    // Before the warnings-off early return below: the car-screen rule on the status poll needs the screen's own time
    // to tell iDrive's answer to our own audio source build from a car screen (#466).
    if (vc > 0 && vc < 50000) { g_screenMs = nowMs() ? nowMs() : 1; g_screenVc = vc; }
    // Fed to the overlay watch whether or not iDrive took our state 13 (on some units it never does - F31 bench
    // 2026-11-05 - so the old "popup widget while state 13 is visible" rule waited ~25 s for another path). The step-aside
    // itself is decided on the next status poll (>= 300 ms later), once a hard key's input has reached the state file.
    if (!holdEnabled()) return true;
    const bool radio = nbt::radioFollowPage(vc, widget) || carKeep().has(vc);   // radio page or kept notice (#426)
    if (radio) { g_keepSeenMs = nowMs() ? nowMs() : 1; g_keepSeenVc = vc; }
    else if (vc > 0 && vc < 50000) g_keepSeenMs = 0;     // another iDrive screen came after it
    if (!warningsOn() && !radio) return true;
    owInit();
    DaemonState d = readDaemonState();
    bool aa = d.pid > 0 && d.overlay && !strcmp(d.state, "connected");
    // A knob turn or push alone (daemon overlay 5) does nothing on our focused blank state, so it explains this screen
    // only where iDrive's focus was elsewhere. CDS reports a new screen 15-50 ms before state 13's focus loss: a loss that
    // recent still counts as focused.
    uint32_t now = nowMs();
    bool knobCounts = !g_aaFocused && (uint32_t)(now - g_aaFocusLostMs) > 500u;
    bool input = aa && (driverInputNow(d) || (knobCounts && knobInputNow(d)));
    if (radio) onRadioPage(vc, widget, d, input);       // before onContext(): it adds the page to the ignore list
    if (!warningsOn()) return true;
    g_ow.onContext(vc, nbt::betweenScreens(vc, widget, title), input, aa, now, knobCounts);   // titled = real screen (rhmiapp-51)
    return true;
}

bool holdEnabled() {
    if (g_holdOn < 0) {
        g_holdOn = envFlagOn("NBT_AA_HOLD", true) ? 1 : 0;
        alog("screen exclusivity (NBT_AA_HOLD): %s", g_holdOn ? "on" : "off");
    }
    return g_holdOn != 0;
}

// A hard key the daemon forwards to the phone (MENU / MAP / NAV / MEDIA / COM / BACK) also reaches iDrive, which leaves
// state 13 for its own screen - and Android Auto then loses the knob and the touch. Default: put iDrive straight back on
// state 13 so Android Auto keeps the screen (car 2026-11-04: nine step-asides in one session, every one of them on a
// forwarded key). NBT_AA_HIDE_ON_KEY=1 restores the old "step aside for the hard key" behaviour.
bool hideOnHardKey() {
    static int v = -1;
    if (v < 0) {
        v = envFlagOn("NBT_AA_HIDE_ON_KEY", false) ? 1 : 0;
        alog("hard keys: %s", v ? "Android Auto steps aside (NBT_AA_HIDE_ON_KEY=1)"
                                : "Android Auto keeps the screen (NBT_AA_HIDE_ON_KEY default)");
    }
    return v != 0;
}

void fireHold(bmw::PluginApp* app, const char* why);
DaemonState readDaemonState(bool fresh);
void settingsBackOnMainPage();

// iDrive went from the reverse / camera / park-assist view back to our page (BACK) while the gear or the sensors still
// say that view should be up: Android Auto comes to the front, as CarPlay does. The next view takes it down again.
void leftViewForOurPage() {
    alog("hold: iDrive left the %s view for the Android Auto screen: Android Auto comes to the front",
         g_cameraCtx > 0 ? "camera" : g_lastGear == kReverseGear ? "reverse" : "park-assist");
    if (g_cameraCtx > 0) {                               // iDrive does not always report our page then (car 2026-12-28)
        g_cameraCtx = 0;
        g_cameraDismissed = false;
        sendToDaemon("camera 0");
    }
    g_lastVc = -1000;                                    // the same camera view opened again must count
    g_ow.reset(nowMs());
    sendShow(true);
    g_prevOverlay = 0;                                   // serviceHold() takes the coming overlay as new (holding)
}

bool onAaFocus(void*, const bmw::Parcel& p) {
    bool f = false;
    p.readBool(f);
    if (g_aaFocused && !f) g_aaFocusLostMs = nowMs();
    if (g_aaFocused != f) g_menuLeave.onFocus(f, nowMs());
    g_aaFocused = f;
    g_aaBlankPage = f && g_aaVisible;
    alog("hold: state %u focus -> %d", kAaState, (int)f);
    // iDrive is on our blank state again. The overlay watch only learns that here (hmi.graphicalContext reports state 13
    // as GFXIDENTIFIER_INVALID 50002), so the same iDrive screen opened again counts as a new one.
    if (f) g_ow.onOwnState(nbt::OverlayWatch::kAaState, nowMs());
    if (g_viewLeft.onFocus(f, pdcOwnsScreen()) && holdEnabled() && !callActive()) {
        const DaemonState d = readDaemonState();
        if (d.pid > 0 && !d.overlay && !strcmp(d.state, "connected")) leftViewForOurPage();
    }
    if (f) settingsBackOnMainPage();                     // Android Auto chosen straight from Settings: restart now too
    if (!f && g_radioPendingMs) {                        // radio page just before this focus loss (onRadioPage)
        const bool recent = (uint32_t)(nowMs() - g_radioPendingMs) < 1000u;
        g_radioPendingMs = 0;
        if (recent && holdEnabled()) {
            DaemonState d = readDaemonState();
            if (radioReholdOk(d) && !driverInputNow(d)) { reholdOverRadio(g_radioPendingVc); return true; }
        }
    }
    // MENU went to Android Auto (daemon overlay 3) but iDrive also left for its main menu: come straight back, so the
    // knob does not drive iDrive's main menu under the picture until the next poll.
    if (!f && g_runApp && holdEnabled() && g_holding && !callActive()) {
        DaemonState d = readDaemonState();
        if (d.pid > 0 && d.overlay == 3 && !d.favouritePeek) fireHold(g_runApp, "a hard key went to Android Auto (immediate)");
    }
    return true;
}

bool onAaVisible(void*, const bmw::Parcel& p) {
    bool v = false;
    p.readBool(v);
    g_aaVisible = v;
    g_aaBlankPage = v && g_aaFocused;
    if (v) { g_aaSeen = true; g_holdTries = 0; g_popupAside = false; }
    alog("hold: state %u visible -> %d", kAaState, (int)v);
    // A favourite key took iDrive to its screen (state 13 left during the key's strip): step aside now, not after the
    // strip and the next poll (~1 s later on the car).
    if (!v && holdEnabled()) {
        DaemonState d = readDaemonState();
        if (nbt::favhold::stepAsideNow(v, g_holding, g_hideSent, d.favouritePeek, !strcmp(d.state, "connected"),
                                       d.pid > 0 && d.overlay)) {
            g_hideSent = true;
            g_holding = false;
            sendToDaemon("hide favourite");
            alog("hold: a favourite key took iDrive off state %u: asked nbt-aad to step aside", kAaState);
            return true;
        }
    }
    // iDrive came back to our blank state by itself while Android Auto is minimized (BACK in iDrive walks its history
    // back to the Android Auto screen; car 2026-10-29: blank screen for 3 s). That is the driver going back to Android
    // Auto, as with CarPlay: bring it to the front. Not in reverse / park assist / a call.
    if (v && !g_holding && holdEnabled() && !callActive() && !pdcOwnsScreen()) {
        DaemonState d = readDaemonState();
        if (d.pid > 0 && !d.overlay && !d.favouritePeek && !strcmp(d.state, "connected")) {
            alog("hold: iDrive went back to the Android Auto screen: asking nbt-aad to come to the front");
            g_ow.reset(nowMs());
            sendShow();
            g_prevOverlay = 0;                           // serviceHold() takes the coming overlay as new (holding)
        }
    }
    return true;
}

void fireHold(bmw::PluginApp* app, const char* why) {
    if (g_holdTries >= 8) { alog("hold: not entering state %u (%s): already tried %d times", kAaState, why, g_holdTries); return; }
    ++g_holdTries;
    g_aaSeen = false;
    g_holdTime = time(NULL);
    app->triggerEvent(kEvHoldAa);
    g_ow.own(nowMs());
    alog("hold: event %u -> state %u (%s, try %d)", kEvHoldAa, kAaState, why, g_holdTries);
}

// From the status poll (1 s). d.overlay = Android Auto is on screen.
// ---- the car opened a screen of its own ----------------------------------------------------------------------------
// iDrive left the blank state (or took its focus) while the daemon saw no driver input at all (overlay 1, not 2/3/4):
// nothing the driver pressed on the knob, the steering wheel or the volume caused it, so the car did - the camera button,
// Side View / Top View / 360, the safety and driver-assistance button, a Check Control warning. Android Auto steps aside
// and STAYS aside; the driver returns through the Android Auto entry, as with native CarPlay. Reverse and park assist
// keep their own automatic return in the daemon. A driving-mode or DSC/DTC change in the last 5 s counts as the driver
// (its rocker and button are not on the bus the daemon watches). NBT_AA_CAR_ASIDE=0 turns this off.
bool carAsideEnabled() {
    static int v = -1;
    if (v < 0) {
        v = envFlagOn("NBT_AA_CAR_ASIDE", true) ? 1 : 0;
        alog("iDrive screens opened by the car (camera, safety, warnings): %s",
             v ? "Android Auto steps aside until the Android Auto entry is chosen" : "ignored (NBT_AA_CAR_ASIDE=0)");
    }
    return v != 0;
}

// This poll: did the driver do anything iDrive may be reacting to? Not a knob turn or push alone (overlay 5, daemon
// v1.9.19+): iDrive does nothing with those on our focused blank state - see knobInputNow().
bool driverInputNow(const DaemonState& d) {
    if (d.overlay >= 2 && d.overlay != 5) return true;   // 2 BACK held, 3 key to the phone, 4 other car control
    time_t now = time(NULL);
    if (g_driveModeChange && now - g_driveModeChange < 5) return true;
    if (g_dscChange && now - g_dscChange < 5) return true;
    return false;
}

// Overlay 5: only the knob turned or was pushed (to the phone) in the last 3 s.
bool knobInputNow(const DaemonState& d) { return d.overlay == 5; }

// A driving-mode or DSC/DTC change in the last s seconds: iDrive's display for it closes by itself.
bool driveModeOrDscWithin(int s) {
    time_t now = time(NULL);
    return (g_driveModeChange && now - g_driveModeChange < s) || (g_dscChange && now - g_dscChange < s);
}

// The status poll's car-screen rules: iDrive is off state 13 (or lost its focus) right after a radio page / kept notice
// with no driver input: put it back instead of stepping aside. False: not that case, or the re-hold guard refused.
bool reholdOverKeptPage() {
    if (!g_keepSeenMs || (uint32_t)(nowMs() - g_keepSeenMs) > 4000u) return false;
    return reholdOverRadio(g_keepSeenVc);
}

void stepAsideForCar(const char* what) {
    char ctx[64] = "";
    FILE* f = fopen(kGctxFile, "r");                     // last hmi.graphicalContext, for the log: which screen it was
    if (f) { if (fgets(ctx, sizeof(ctx), f)) ctx[strcspn(ctx, "\r\n")] = 0; fclose(f); }
    g_popupAside = true;
    g_hideSent = true;
    g_holding = false;
    char msg[32];
    snprintf(msg, sizeof(msg), "hide car %d", g_ow.current());
    sendToDaemon(msg);
    alog("car screen: iDrive %s with no driver input (%s): Android Auto steps aside until the entry is chosen",
         what, ctx[0] ? ctx : "no graphicalContext yet");
}

// NBT_AA_OWN_SOURCE=0: iDrive's screen after our own audio source build is left to the usual rules again (#466).
bool ownSourceReholdOn() {
    static int v = -1;
    if (v < 0) {
        v = envFlagOn("NBT_AA_OWN_SOURCE", true) ? 1 : 0;
        alog("iDrive's media screen after nbt-aad asks for its own audio source: %s",
             v ? "Android Auto keeps the screen (NBT_AA_OWN_SOURCE default)"
               : "left to the usual car-screen rules (NBT_AA_OWN_SOURCE=0)");
    }
    return v != 0;
}

// #466: on this car iDrive opens its Media/Radio screen (context 20 'LT_Button_1Row_1CheckLeft_1IconLeft', once 1796
// 'Note') 200-450 ms after nbt-aad asks for its own Entertainment audio source ("audioconn -b 0x1d0") - at session
// start and again after every Assistant answer (mic close with NBT_BROWSER_REFOCUS, or the source rebuilt when music
// resumes). That screen takes state 13's focus, and the status poll below saw "iDrive on its own screen with no driver
// input" and stepped aside: "Connected over Wi-Fi" after every voice command. It is our own doing, so put state 13
// back once instead of stepping aside (the car closes it at once: 'hold: event 52 taken: iDrive screen 20 -> 50010
// after 15 ms'). Still there after that = a car screen that only happened to arrive then (#68): the next poll's
// normal rules decide. False = not that case.
bool reholdOverOwnSource(bmw::PluginApp* app, const DaemonState& d) {
    if (!ownSourceReholdOn() || d.pid <= 0 || !d.srcBuildMs || !g_screenMs) return false;
    nbt::OwnSourceScreenIn in;
    in.known = true;
    in.lagMs = (int32_t)(g_screenMs - d.srcBuildMs);
    in.tried = (g_ownTriedMs == g_screenMs && g_ownTriedVc == g_screenVc);
    if (!nbt::ownSourceScreen(in)) return false;
    g_ownTriedMs = g_screenMs;
    g_ownTriedVc = g_screenVc;
    char why[200];
    snprintf(why, sizeof(why), "iDrive screen %d came up %d ms after nbt-aad asked for its own audio source: Android "
             "Auto keeps the screen (#466)", g_screenVc, (int)in.lagMs);
    g_holdTries = 0;                                 // fresh budget: a key burst may have used it up
    fireHold(app, why);
    return true;
}

// Show iDrive warnings: Android Auto steps aside for an iDrive screen until it closes (overlay_watch.hpp). Same order as
// reverse / park assist: picture down at once, no re-hold of state 13 while it is up.
void stepAsideForOverlay() {
    g_popupAside = true;
    g_hideSent = true;
    g_holding = false;
    char msg[32];
    snprintf(msg, sizeof(msg), "hide popup %d", g_ow.aside());
    sendToDaemon(msg);
}

void serviceHold(bmw::PluginApp* app, const DaemonState& d) {
    if (!holdEnabled()) return;
    static bool favouriteAside = false;
    if (d.pid > 0 && d.favouritePeek && !strcmp(d.state, "connected")) {
        // Suspend focus enforcement while the native strip is shown. v2 keeps AA visible;
        // remember its actual logical visibility so a genuine exit/camera transition is still handled.
        // A rise stays pending (favourite_hold.hpp): Android Auto that came on screen during the strip still needs
        // state 13 held under it, or iDrive keeps its old screen and a favourite for that screen does nothing.
        g_prevOverlay = nbt::favhold::prevOverlayDuringPeek(d.overlay != 0, g_prevOverlay);
        favouriteAside = true;
        return;
    }
    if (favouriteAside) {
        favouriteAside = false;
        // Driver navigation or another owner cancelled the peek: remain native, but let BACK/history
        // re-enter AA through the normal onAaVisible path later. Do not issue a spurious Go Home event.
        if (!d.overlay) g_holding = false;
    }
    bool overlay = d.pid > 0 && d.overlay;
    bool rose = overlay && !g_prevOverlay, fell = !overlay && g_prevOverlay;
    g_prevOverlay = overlay ? 1 : 0;
    if (warningsOn()) {
        owInit();
        bool aa = overlay && !strcmp(d.state, "connected");
        bool reverse = reverseOwnsScreen(), pdc = pdcOwnsScreen(), call = callActive();
        int ctx = g_ow.current();
        g_ow.ownSource(d.pid > 0 ? d.srcBuildMs : 0u);
        switch (g_ow.poll(nowMs(), aa, aa && driverInputNow(d), reverse || pdc || call, aa && knobInputNow(d))) {
        case nbt::OverlayWatch::STEP_ASIDE:
            stepAsideForOverlay();
            alog("warnings: iDrive context %d came up on its own over Android Auto (screen under it: %d): Android Auto "
                 "steps aside until it closes", g_ow.aside(), g_ow.asideFrom());
            return;
        case nbt::OverlayWatch::COME_BACK:
            alog("warnings: iDrive context %d closed (back on %d for 2 s): Android Auto comes back", g_ow.aside(), ctx);
            g_popupAside = false;
            g_wantHome = false;
            g_prevOverlay = 0;                           // the coming overlay is new: serviceHold() holds state 13 again
            sendShow();
            return;
        case nbt::OverlayWatch::DRIVER:
            alog("warnings: iDrive context %d follows driver input: not a warning, hold as usual", ctx);
            break;
        case nbt::OverlayWatch::BLOCKED:
            alog("warnings: iDrive context %d during reverse / park assist / a call: left to that logic", ctx);
            break;
        case nbt::OverlayWatch::OWN_SOURCE:
            // iDrive opened its media screen because nbt-aad built the Entertainment audio source (after Assistant,
            // on music start): ours, not a warning. Put iDrive straight back on state 13 (fresh fireHold budget).
            alog("warnings: iDrive context %d came up %d ms after nbt-aad built its audio source: not a popup, Android "
                 "Auto keeps the screen", ctx, g_ow.sourceLagMs());
            if (!g_holding || callActive()) break;
            g_holdTries = 0;
            fireHold(app, "iDrive opened its media screen for our audio source: Android Auto keeps the screen");
            return;
        default:
            break;
        }
    }
    if (rose) {
        g_holdTries = 0;
        g_hideSent = false;
        g_holdGaveUp = false;
        g_popupAside = false;                            // Android Auto is on screen again: normal holding resumes
        g_holding = true;
        if (!g_aaVisible) fireHold(app, "Android Auto came on screen");
        return;
    }
    if (fell) {
        // Android Auto stepped aside by itself (phone's exit icon, BACK hold, signal lost) while iDrive still shows our
        // blank state: give the driver the iDrive main menu. Not in reverse (the camera returns to us, then the
        // overlay comes back) and not when a hard key already took iDrive somewhere else.
        bool reverse = reverseOwnsScreen(), pdc = pdcOwnsScreen();
        // Driving mode or DSC/DTC just changed with "Show driving mode changes" ticked: the daemon steps aside for
        // iDrive's display and comes back by itself, so stay on the blank state (like reverse). Before rhmiapp-37 a DSC
        // change sent iDrive to its main menu here (car 2026-11-05, twice in one drive).
        bool drivemode = driveModeOn() && driveModeOrDscWithin(15);
        if (drivemode) {
            alog("hold: Android Auto stepped aside for the driving-mode / DSC display: staying on state %u", kAaState);
        } else if (g_aaVisible && !g_hideSent && !reverse && !pdc) {
            app->triggerEvent(kEvGoHome);
            alog("hold: Android Auto stepped aside: event %u -> iDrive main menu", kEvGoHome);
        } else {
            alog("hold: Android Auto stepped aside (state %u visible %d, hard key %d, reverse %d, park assist %d)", kAaState,
                 (int)g_aaVisible, (int)g_hideSent, (int)reverse, (int)(g_lastPdc == kPdcActive && !g_pdcDismissed));
        }
        g_holding = false;
        return;
    }
    if (g_aaVisible) g_callEnd = 0;                      // back on our state after a call: nothing to restore
    // Stepped aside for an iDrive warning (Check Control, collision, camera...): stay aside. Re-holding here is what
    // hid those warnings in the first place; the Android Auto entry (or state 13 becoming visible) brings it back.
    if (g_popupAside) return;
    // BACK is held on the knob (daemon v1.8.26+ writes overlay 2): iDrive took the press as well and left the blank
    // state. Leave it alone: the hold may be about to minimize Android Auto (then `fell` above sends iDrive home), and a
    // short press is re-held on the poll after the release. rhmiapp-11 re-focused here and fought the minimize.
    if (d.overlay == 2) {
        static time_t s_logged = 0;
        if (time(NULL) - s_logged > 10) { s_logged = time(NULL); alog("hold: BACK held on the knob: not re-holding until it is released"); }
        return;
    }
    // OPTIONS (car 2026-10-28): iDrive opens its options panel over our blank state, under the Android Auto picture;
    // state 13 may stay visible but lose focus, so the knob drives the hidden panel. Put the focus back on state 13
    // (closes the panel, like BACK would). Seen on two polls in a row; popups (calls, volume) refuse focus events, and
    // fireHold() gives up after 8 tries.
    static int s_unfocused = 0;
    static bool s_unfocusedInput = false;                // driver input seen at any poll of this focus loss
    if (overlay && g_holding && g_aaVisible && !g_aaFocused && !callActive()) {
        if (driverInputNow(d)) s_unfocusedInput = true;  // a knob turn / push alone cannot take state 13's focus
        if (++s_unfocused >= 2 && time(NULL) - g_holdTime >= 1) {
            s_unfocused = 0;
            bool input = s_unfocusedInput;
            s_unfocusedInput = false;
            bool blocked = pdcOwnsScreen();
            nbt::FocusLossIn in;
            in.input = input;
            in.blocked = blocked;
            in.carAside = carAsideEnabled();
            in.warnings = warningsOn();
            in.driveModeDisplay = driveModeOrDscWithin(nbt::kDriveModeDisplayS);
            nbt::FocusLossAction act = nbt::focusLossAction(in);
            if (act == nbt::FL_WAIT) {
                // iDrive's driving-mode / DSC display (#400): event 52 is refused while it is up and it gives the
                // focus back by itself; stepping aside here left the driver on "Connected over Wi-Fi".
                static time_t s_logged = 0;
                time_t key = g_driveModeChange > g_dscChange ? g_driveModeChange : g_dscChange;
                if (s_logged != key) {
                    s_logged = key;
                    alog("hold: state %u lost the focus to the driving-mode / DSC display: waiting for it to close", kAaState);
                }
                return;
            }
            if (act == nbt::FL_CAR_ASIDE) {
                if (reholdOverOwnSource(app, d)) return;
                if (reholdOverKeptPage()) return;
                stepAsideForCar("took the focus");
                return;
            }
            // Show iDrive warnings: an iDrive screen holds the focus with no driver input in this episode, one the
            // overlay watch let through (it came up while Android Auto was down for park assist, within 2 s of our own
            // event 52, or just after a key). Event 52 does not close it - the safety menu refused it for 34 s under the
            // picture while the knob drove it unseen (car 2026-11-05) - so step aside until it closes. Not within 15 s
            // of a driving-mode / DSC change: that display (2.6-8 s in the car logs) closes by itself, checkbox on or off.
            if (act == nbt::FL_WARN_ASIDE && g_ow.takeAside(nowMs())) {
                stepAsideForOverlay();
                alog("warnings: iDrive context %d holds the focus over Android Auto with no driver input: Android Auto "
                     "steps aside until it closes", g_ow.aside());
                return;
            }
            if (cameraOwnsScreen()) return;              // a camera view took the focus: the daemon steps aside
            fireHold(app, "state lost focus (OPTIONS panel?)");
        }
        return;
    }
    s_unfocused = 0;
    s_unfocusedInput = false;
    if (!overlay || !g_holding || g_aaVisible) return;
    if (time(NULL) - g_holdTime < 1) return;            // iDrive needs a moment to show the state
    // MENU with "MENU opens iDrive" on: iDrive is on its main menu and nbt-aad is minimizing Android Auto; its overlay 0
    // is on the way. Re-holding here showed the blank state for a second before `fell` sent iDrive home again.
    if (g_menuLeave.suppress(menuIdriveOn(), d.overlay, nowMs())) {
        static uint32_t s_logged = 0;
        if (!s_logged || (uint32_t)(nowMs() - s_logged) > 5000u) {
            s_logged = nowMs() | 1u;
            alog("hold: MENU opened iDrive's main menu (menu-idrive on): waiting for nbt-aad to minimize, no re-hold");
        }
        return;
    }
    if (g_menuLeave.gaveUp())
        alog("hold: nbt-aad did not minimize %u ms after MENU: holding state %u as before", nbt::MenuLeave::kWaitMs, kAaState);
    if (g_aaSeen && inOurMenu()) {
        // BACK popped iDrive from state 13 to our menu (state 10), or a stray knob push went on into the Settings page
        // (state 14): both belong to the phone, put iDrive straight back on the blank state. Also during a call:
        // iDrive's own call screen never focuses our menu.
        fireHold(app, callActive() ? "BACK returned to our menu during a call"
                                   : (g_settingsFocused ? "in our Settings page" : "BACK returned to our menu"));
        return;
    }
    if (callActive()) {
        // A call: Android Auto shows it, so it stays on screen even though iDrive switched to its own call screen
        // (that is not a hard key). Do not pull iDrive away from the call either; we come back when it ends.
        static time_t s_logged = 0;
        if (s_logged != g_holdTime) { s_logged = g_holdTime; alog("hold: call in progress: Android Auto stays up, state %u released", kAaState); }
        g_aaSeen = true;                                 // the state was ours before the call: re-enter afterwards
        return;
    }
    if (g_callEnd && time(NULL) - g_callEnd < 10) {      // call just ended: iDrive is still on its call screen
        g_callEnd = 0;
        fireHold(app, "call ended");
        return;
    }
    if (!g_aaSeen) {
        // Event 52 not (yet) honoured: iDrive refuses focus events while a popup is open, and more than 10 while our
        // app is not the active one. Retry a few times, then leave things as before (overlay up, iDrive underneath).
        // A burst of hard keys (COM, MAP...) can keep iDrive refusing event 52 for several seconds (car 2026-10-29: gave
        // up after 3 tries during a COM burst, iDrive's COM screen stayed under Android Auto): keep trying up to the
        // fireHold() cap while keys keep going to the phone, and for 6 s after the last one.
        static time_t s_keyTime = 0;
        if (d.overlay == 3) s_keyTime = time(NULL);
        int maxTries = (s_keyTime && time(NULL) - s_keyTime < 6) ? 8 : 3;
        if (g_holdTries < maxTries) fireHold(app, "retry: state not shown yet");
        else if (!g_holdGaveUp) { g_holdGaveUp = true; alog("hold: iDrive did not show state %u: knob/touch may reach iDrive this time", kAaState); }
        return;
    }
    if (inOurMenu()) {
        fireHold(app, g_settingsFocused ? "back in our Settings page" : "BACK returned to our menu");  // BACK goes to the phone; keep iDrive on the blank state
    } else {
        // Neither our blank state nor our menu: a hard key (MENU / MEDIA / NAV / COM / MAP / OPTION) took iDrive
        // elsewhere, the way MENU leaves native CarPlay. Android Auto steps aside; the iDrive entry brings it back.
        // Confirmed on the next poll, so an incoming call's status (CDS) can arrive first.
        // Except MENU by default (daemon overlay 3): it opened Android Auto's own menu, so iDrive goes back to state 13.
        if (d.overlay == 3) { fireHold(app, "a hard key went to Android Auto"); return; }
        if (pdcOwnsScreen()) return;   // camera / PDC view: the daemon steps aside itself
        // Confirmed over two polls, and only if neither saw driver input (the 3 s input window can run out while iDrive
        // is still on the screen the driver opened).
        static time_t s_carLeft = 0;
        static bool s_carLeftInput = false;
        if (carAsideEnabled() && !warningsOn()) {          // with warnings on, the overlay watch decides
            // A knob turn / push counts here: iDrive is off our blank state, so it may have acted on it.
            bool inputNow = driverInputNow(d) || knobInputNow(d);
            // iDrive's driving-mode / DSC display may replace state 13 instead of only taking its focus (#400): it
            // closes by itself, so wait out its 15 s unless a key or the knob was used.
            bool keyNow = (d.overlay >= 2 && d.overlay != 5) || knobInputNow(d);
            if (!keyNow && driveModeOrDscWithin(nbt::kDriveModeDisplayS)) { s_carLeft = 0; s_carLeftInput = false; return; }
            if (!s_carLeft || time(NULL) - s_carLeft > 3) { s_carLeft = time(NULL); s_carLeftInput = inputNow; return; }
            bool input = s_carLeftInput || inputNow;
            s_carLeft = 0;
            s_carLeftInput = false;
            if (!input) {
                if (reholdOverOwnSource(app, d)) return;
                if (reholdOverKeptPage()) return;
                stepAsideForCar("left state 13 for its own screen");
                return;
            }
        }
        if (!hideOnHardKey()) {
            // Android Auto keeps the screen: the key already went to the phone, so put iDrive back on state 13 instead of
            // letting its own screen take the knob. Each key press gets a fresh budget, so a burst of keys cannot use up
            // fireHold()'s 8 tries and leave iDrive on its own screen.
            g_holdTries = 0;
            fireHold(app, "iDrive left state 13 on a forwarded hard key: Android Auto keeps the screen");
            return;
        }
        static time_t s_leftSeen = 0;
        if (!s_leftSeen || time(NULL) - s_leftSeen > 3) { s_leftSeen = time(NULL); return; }
        s_leftSeen = 0;
        g_hideSent = true;
        g_holding = false;
        sendToDaemon("hide key");
        alog("hold: iDrive left state %u (hard key): asked nbt-aad to step aside", kAaState);
    }
}

void startDaemonOrShow() {
    g_autostartPid = 0;                               // the driver is taking over the automatic handoff
    g_popupAside = false;                            // the driver asked for Android Auto: clear a warning step-aside
    g_ow.reset(nowMs());
    DaemonState d = readDaemonState(true);               // the driver pressed Start: never launch a second daemon
    g_wantHome = true;
    g_startTime = time(NULL);
    if (d.pid != 0) {
        alog("start: nbt-aad already running (pid %d, %s): asking it to come to the front", d.pid, d.state);
        sendShow();
        if (!strcmp(d.state, "connected") && holdEnabled()) {
            g_wantHome = false;                          // serviceHold() puts iDrive on state 13 once the overlay is up
            g_prevOverlay = 0;                           // treat the coming overlay as new (also when it never went down)
        } else if (!strcmp(d.state, "connected")) {      // already projecting: leave our menu right away
            g_wantHome = false;
            unsigned ev = menuReturnEvent();
            if (ev && g_runApp) { g_runApp->triggerEvent(ev); alog("start: already connected -> event %u", ev); }
        }
    } else {
        launchDaemon();
    }
}

void beginStop(bool restart) {
    g_autostartPid = 0;
    DaemonState d = readDaemonState(true);               // driver action
    g_restartAfterStop = restart;
    if (d.pid == 0) {
        alog("%s: nbt-aad is not running", restart ? "restart" : "force stop");
        if (restart) { g_lastLaunch = 0; startDaemonOrShow(); }
        return;
    }
    g_stopPid = (pid_t)d.pid;                            // -1: UDP quit only, never infer exit from a missing pong
    g_stoppingDaemon = d.identity;
    g_stopTime = time(NULL);
    g_stopStage = 0;
    g_stopSawPort = false;
    g_stopSilentSince = 0;
    g_wantHome = false;
    g_entryStart = false;
    sendToDaemon("quit");
    alog("%s: sent 'quit' to nbt-aad pid %d", restart ? "restart" : "force stop", d.pid);
}

// ---- screen recovery after an unclean daemon exit -----------------------------------------------------------------
// A clean exit (quit, SIGTERM/SIGINT, Force Stop's first two stages) hides the overlay, hands LayerManager surface
// 1280 back to the factory CarPlay geometry and removes the state file. SIGKILL (Force Stop's last stage, slay -9) or
// a crash does none of that: the state file stays behind with a dead pid. Then we do the daemon's hide sequence
// ourselves (only if Android Auto was on screen) and always restore the CarPlay regions the daemon saved at start.
const char* const kLmTool  = "/opt/sys/bin/LayerManagerControl";
const char* const kLmSaved = "/dev/shmem/nbt-aad-lm1280";   // "src x y w h dst x y w h" (src/lm_geometry.hpp)
// Android Auto's own LayerManager surface (daemon v1.9.20+, default 1282), written by the daemon at start. Missing:
// a daemon that shares CarPlay's surface 1280.
const char* const kAaSurfaceFile = "/dev/shmem/nbt-aad-surface";

int aaSurfaceOfDaemon() {
    FILE* f = fopen(kAaSurfaceFile, "r");
    int id = 0;
    if (f) {
        if (fscanf(f, "%d", &id) != 1) id = 0;
        fclose(f);
    }
    return id > 0 && id <= 65535 ? id : 1280;
}

void runLm(const char* a1, const char* a2, const char* a3, const char* a4, const char* a5 = NULL,
           const char* a6 = NULL, const char* a7 = NULL, const char* a8 = NULL, const char* a9 = NULL) {
    char* argv[] = { const_cast<char*>(kLmTool), const_cast<char*>(a1), const_cast<char*>(a2), const_cast<char*>(a3),
                     const_cast<char*>(a4), const_cast<char*>(a5), const_cast<char*>(a6), const_cast<char*>(a7),
                     const_cast<char*>(a8), const_cast<char*>(a9), NULL };
    int nul = open("/dev/null", O_RDWR);
    if (nul < 0) return;
    pid_t pid = -1;
#ifdef __QNX__
    int fdmap[3] = { nul, nul, nul };
    struct inheritance inh;
    memset(&inh, 0, sizeof(inh));
    inh.flags = SPAWN_SETSIGDEF;
    sigfillset(&inh.sigdefault);
    pid = spawn(kLmTool, 3, fdmap, &inh, argv, environ);
#else
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, nul, 0);
    posix_spawn_file_actions_adddup2(&fa, nul, 1);
    posix_spawn_file_actions_adddup2(&fa, nul, 2);
    if (posix_spawn(&pid, kLmTool, &fa, NULL, argv, environ) != 0) pid = -1;
    posix_spawn_file_actions_destroy(&fa);
#endif
    close(nul);
    if (pid > 0) { int st; waitpid(pid, &st, 0); }    // in order, like the daemon's system() calls
}

void recoverScreenIfUnclean() {
    FILE* f = fopen(kStateFile, "r");
    if (!f) return;                                      // clean exit (or never started)
    char st[24] = "";
    int pid = 0, ov = 0;
    int n = fscanf(f, "%23s %d %d", st, &pid, &ov);
    fclose(f);
    if (n < 2 || pid <= 0 || pidAlive(pid)) return;
    alog("nbt-aad pid %d is gone without a clean exit (state '%s', overlay %d): restoring the screen", pid, st, n >= 3 ? ov : 0);
    if (n >= 3 && ov) {                                  // Android Auto was on screen: the daemon's hide sequence
        char aa[12];
        snprintf(aa, sizeof(aa), "%d", aaSurfaceOfDaemon());   // never CarPlay's 1280 unless the daemon shared it
        runLm("set", "layer", "0x80000000", "render", "order", "0x100");
        runLm("set", "surface", "256", "visibility", "1");
        runLm("set", "surface", aa, "visibility", "0");
    }
    // CarPlay's regions only matter where the daemon shared surface 1280 with it (NBT_AA_SURFACE=1280).
    FILE* g = aaSurfaceOfDaemon() == 1280 ? fopen(kLmSaved, "r") : NULL;
    int r[8];
    if (g && fscanf(g, "src %d %d %d %d dst %d %d %d %d", &r[0], &r[1], &r[2], &r[3], &r[4], &r[5], &r[6], &r[7]) == 8 &&
        r[2] > 0 && r[3] > 0 && r[6] > 0 && r[7] > 0) {
        char v[8][12];
        for (int i = 0; i < 8; ++i) snprintf(v[i], sizeof(v[i]), "%d", r[i]);
        runLm("set", "surface", "1280", "source", "region", v[0], v[1], v[2], v[3]);
        runLm("set", "surface", "1280", "destination", "region", v[4], v[5], v[6], v[7]);
        alog("CarPlay geometry restored from %s: source %s,%s %sx%s, destination %s,%s %sx%s", kLmSaved,
             v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);
    } else {
        alog("no saved CarPlay geometry (%s) or Android Auto on its own surface: surface 1280 left as it is", kLmSaved);
    }
    if (g) fclose(g);
    unlink(kStateFile);
}

// The daemon is gone: restore the screen if it could not, then run at most one queued Restart.
void finishStopAndMaybeRestart() {
    recoverScreenIfUnclean();                            // SIGKILL stage: the daemon could not clean up
    if (g_restartAfterStop) {
        g_restartAfterStop = false;
        g_lastLaunch = 0;
        alog("restart: starting nbt-aad again");
        startDaemonOrShow();
    }
}

// Stop / restart progress, called from the status poll (1 s).
void serviceStop() {
    if (!g_stopPid) return;
    if (g_stopPid < 0) {
        DaemonState d = readDaemonState();               // a state file may have appeared: escalate by pid then
        if (d.pid > 0) { g_stopPid = (pid_t)d.pid; g_stoppingDaemon = d.identity; }
    }
    long waited = (long)(time(NULL) - g_stopTime);
    if (g_stopPid < 0) {                                 // no verified pid: 'quit' is all we can do
        // A Restart must not be dropped just because the state file's pid never verified (#401 review F2:
        // a daemon started from another path/binary, or a replaced state file). Nothing may be signalled without
        // identity, so exit is proven by the control port instead: every nbt-aad claims UDP 52790 before it can do
        // anything, and once this stop has seen the port live, a port that is free and silent for two polls is a
        // real exit, not a lost pong. All checks are non-blocking (socket ops only), so this stays inside the 1 s
        // status poll on iDrive's shared plugin thread - never a sleep or a wait here (#370).
        bool portUp = controlPortBound() || controlPortBusy(false);
        if (portUp) {
            g_stopSawPort = true;
            g_stopSilentSince = 0;
        } else if (g_stopSawPort && waited >= 3) {       // 3 s: the daemon may still be claiming the port
            if (!g_stopSilentSince) g_stopSilentSince = time(NULL);
            else if (time(NULL) - g_stopSilentSince >= 2) {   // outlasts controlPortBusy()'s 3 s pong window
                alog("nbt-aad pid unknown: control port %u free and silent %ld s after 'quit': treating it as exited",
                     (unsigned)kDaemonCtlPort, waited);
                g_stopPid = 0;
                g_stopSawPort = false;
                g_stopSilentSince = 0;
                finishStopAndMaybeRestart();
                return;
            }
        }
        if (waited >= 10) {                              // still bound/answering (or never seen): unconfirmed
            alog("nbt-aad pid unknown 10 s after 'quit': exit unconfirmed, no signal or restart");
            g_stopPid = 0;
            g_restartAfterStop = false;
        }
        return;
    }
    bool gone = !pidAlive((int)g_stopPid);
    if (!gone) {
        DaemonIdentity current;
        DaemonIdentityResult identity = queryDaemonIdentity((int)g_stopPid, current, &g_stoppingDaemon);
        if (identity == IDENTITY_OTHER) {
            alog("stop target pid %d is no longer the verified daemon; no signal or restart", (int)g_stopPid);
            g_stopPid = 0;
            g_restartAfterStop = false;
            return;
        }
        if (identity == IDENTITY_UNAVAILABLE) {
            gone = !pidAlive((int)g_stopPid);             // exit may have happened between kill(0) and procfs reads
            if (!gone) {
                if (time(NULL) - g_stopTime >= 12) {
                    alog("stop target pid %d identity unavailable after 12 s: exit unconfirmed, no signal or restart", (int)g_stopPid);
                    g_stopPid = 0;
                    g_restartAfterStop = false;
                }
                return;                                // wait for verified exit; never escalate an unavailable identity
            }
        }
    }
    if (gone) {
        alog("nbt-aad (pid %d) has exited", (int)g_stopPid);
        g_stopPid = 0;
        finishStopAndMaybeRestart();
        return;
    }
    if (g_stopStage == 0 && waited >= 3) {
        alog("nbt-aad pid %d still running 3 s after 'quit': SIGTERM", (int)g_stopPid);
        kill(g_stopPid, SIGTERM);
        g_stopStage = 1;
    } else if (g_stopStage == 1 && waited >= 10) {
        // 10 s (was 6 s): SIGTERM runs the same clean shutdown as 'quit', which took 4-5 s on the tester's car
        // (2026-10-29); SIGKILL skips it (surface 1280 / CarPlay geometry left for recoverScreenIfUnclean()).
        alog("nbt-aad pid %d still running 10 s after 'quit': SIGKILL", (int)g_stopPid);
        kill(g_stopPid, SIGKILL);
        g_stopStage = 2;
    } else if (g_stopStage == 2 && waited >= 12) {
        alog("nbt-aad pid %d survived SIGKILL; giving up", (int)g_stopPid);
        g_stopPid = 0;
        g_restartAfterStop = false;
    }
}


// ---- connecting animation ------------------------------------------------------------------------------------------
GearRunnable g_spinRunnable;
void* g_spinVtbl[5];
bool g_spinWanted = false;     // set by the status poll while nbt-aad is connecting
bool g_spinRunning = false;    // the Runnable is posted
unsigned g_spinFrame = 0;

void spinRun(void* /*self*/) {
    bmw::PluginApp* app = g_runApp;
    if (!app) { g_spinRunning = false; return; }
    if (!g_spinWanted) {                                 // done: back to the normal icon
        bmw::ImageID icon(kImgEntryIcon);
        app->updateModel(kEntryImageModel, icon);
        g_spinRunning = false;
        return;
    }
    bmw::ImageID frame(kImgSpinFirst + (g_spinFrame++ % kSpinFrames));
    app->updateModel(kEntryImageModel, frame);
    app->post(reinterpret_cast<bmw::Runnable*>(&g_spinRunnable), kSpinMs);
}

void setConnectingAnimation(bmw::PluginApp* app, bool on) {
    if (on == g_spinWanted) return;
    g_spinWanted = on;
    bmw::Parcel busy(on);
    app->setProperty(kStartButton, kPropWaiting, busy);  // busy ring on our menu (when it is on screen)
    alog("connecting animation %s (entry icon frames, Start row busy ring)", on ? "on" : "off");
    if (on && !g_spinRunning) {
        void** base = reinterpret_cast<void**>(dlsym(RTLD_DEFAULT, "_ZTVN3bmw8RunnableE"));
        if (base) memcpy(g_spinVtbl, base, sizeof(g_spinVtbl));
        else { g_spinVtbl[0] = NULL; g_spinVtbl[1] = NULL; }
        g_spinVtbl[2] = reinterpret_cast<void*>(&runnableNoop);
        g_spinVtbl[3] = reinterpret_cast<void*>(&runnableNoop);
        g_spinVtbl[4] = reinterpret_cast<void*>(&spinRun);
        g_spinRunnable.vptr = g_spinVtbl + 2;
        g_spinRunning = true;
        app->post(reinterpret_cast<bmw::Runnable*>(&g_spinRunnable), kSpinMs);
    }
}

// ---- checkbox flag files ------------------------------------------------------------------------------------------
// A checkbox pressed: its flag files are the state (src/nbt_paths.hpp). On: both are removed, <data dir>/<name> and
// the hand-made <app dir>/<name> (which may sit on a read-only partition). Off: <data dir>/<name> is created, with
// "1\n" in it when `one`. `what` starts the log lines.
void flipFlag(const char* name, const char* what, bool one) {
    const nbt::FilePath flag = nbt::dataFile(name), manual = nbt::appFile(name);
    if (fileExists(flag.c_str()) || fileExists(manual.c_str())) {
        if (fileExists(flag.c_str()) && unlink(flag.c_str()) != 0)
            alog("%s: cannot remove %s (errno %d)", what, flag.c_str(), errno);
        if (fileExists(manual.c_str()) && unlink(manual.c_str()) != 0)
            alog("%s: cannot remove %s (errno %d, read-only?): remove it by hand", what, manual.c_str(), errno);
    } else {
        nbt::makeDataDir();                              // EEXIST is fine
        int fd = open(flag.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0) alog("%s: cannot create %s (errno %d)", what, flag.c_str(), errno);
        else {
            if (one) { ssize_t w = write(fd, "1\n", 2); (void)w; }
            close(fd);
        }
    }
}

// ---- start with the car --------------------------------------------------------------------------------------------
time_t g_initTime = 0;
bool g_autostartDone = false;
bool g_autostartShown = false;

bool autostartOn() { return nbt::flagSet(kAutostartFlag); }

extern bmw::PluginApp* g_app;      // defined further down the file
void writeClusterChoice(const char* value) {
    nbt::makeDataDir();
    FILE* f = fopen(nbt::dataFile(kClusterFlag).c_str(), "w");
    if (!f) { alog("cluster: cannot write %s", nbt::dataFile(kClusterFlag).c_str()); return; }
    fprintf(f, "%s\n", value);
    fclose(f);
    alog("cluster: chose %s (applies at the next Start / Restart)", value);
}

int clusterChoice() {
    char v[24];
    if (!nbt::flagText(kClusterFlag, v, sizeof(v))) return -1;
    for (int i = 0; i < kClusterCount; ++i) if (!strcmp(v, kClusterValues[i])) return i;
    return -1;
}

void showClusterType(bmw::PluginApp* app) {
    const int sel = clusterChoice();
    for (int i = 0; i < kClusterCount; ++i) app->updateModel(kClusterModels[i], i == sel);
    alog("settings: HUD profile %s", sel < 0 ? "(unset: NBT_CLUSTER or j29)" : kClusterValues[sel]);
}

bool onClusterPick(int which) {
    writeClusterChoice(kClusterValues[which]);
    if (g_app) showClusterType(g_app);      // the tick must move on the press, not on re-entry
    return true;
}
bool onClusterJ29(void*, const bmw::Parcel&) { return onClusterPick(0); }
bool onCluster6wa(void*, const bmw::Parcel&) { return onClusterPick(1); }
bool onCluster6wb(void*, const bmw::Parcel&) { return onClusterPick(2); }
const int kF15Choice = 3;
bool onCluster6waF15(void*, const bmw::Parcel&) { return onClusterPick(kF15Choice); }
bool onCluster6waF30(void*, const bmw::Parcel&) { return onClusterPick(4); }
bool onClusterG30(void*, const bmw::Parcel&) { return onClusterPick(5); }
bool onClusterFocus(void*, const bmw::Parcel& p) {
    bool focused = false;
    p.readBool(focused);
    if (focused && g_app) showClusterType(g_app);
    return true;
}

void showVolumeStyle(bmw::PluginApp* app) {
    const nbt::VolumeMode mode = nbt::readVolumeMode();
    for (int i = 0; i < nbt::kVolumeModeCount; ++i) app->updateModel(kVolumeStyleModels[i], i == mode);
}

template <int Mode> bool onVolumeStylePick(void*, const bmw::Parcel&) {
    if (!writeDisplayPreference(nbt::kVolumeStyleFile, "volume-style.next", nbt::kVolumeModeValues[Mode]))
        alog("volume style: cannot save preference");
    if (g_app) showVolumeStyle(g_app);
    return true;
}

// The stored choice, always a known value ("auto" when the file is missing or odd).
std::string readVehicleChoice() {
    FILE* f = fopen(vehicleChoiceFile().c_str(), "r");
    if (!f) return "auto";
    char v[24] = {0};
    if (fscanf(f, "%23s", v) != 1) v[0] = 0;
    fclose(f);
    for (int i = 0; i < 5; ++i) if (!strcmp(v, kVehicleNames[i])) return std::string(v);
    return "auto";
}
bool writeVehicleChoice(const char* v) {
    nbt::makeDataDir();
    const nbt::FilePath nextPath = nbt::dataFile("vehicle.next");
    const char* next = nextPath.c_str();
    FILE* f = fopen(next, "w");
    if (!f) { alog("vehicle: cannot save errno=%d", errno); return false; }
    bool ok = fprintf(f, "%s\n", v) > 0;
    if (fclose(f) != 0) ok = false;
    if (ok && rename(next, vehicleChoiceFile().c_str()) == 0) return true;
    unlink(next); alog("vehicle: save failed errno=%d", errno);
    return false;
}
void showVehicleChoice(bmw::PluginApp* app) {
    if (!app) return;
    const std::string cur = readVehicleChoice();
    for (int i = 0; i < 5; ++i) app->updateModel(kVehicleModels[i], cur == kVehicleNames[i]);
    g_vehicleAtEntry = cur;
}
template <int Mode> bool onVehiclePick(void*, const bmw::Parcel&) {
    if (writeVehicleChoice(kVehicleNames[Mode])) {
        alog("vehicle choice -> %s (nbt-aad reads it at its next start)", kVehicleNames[Mode]);
        if (g_app) showVehicleChoice(g_app);
    }
    return true;
}
bool onVehicleFocus(void*, const bmw::Parcel& p) {
    bool f = false; p.readBool(f);
    if (f && g_app) showVehicleChoice(g_app);
    return true;
}

// Live status line: the daemon writes a short token with every UI-state record, and this turns it into a sentence.
// The daemon's own state file decides "not running", so the line cannot claim a session that is not there.
void showAutostart(bmw::PluginApp* app) {
    bool on = autostartOn();
    app->updateModel(kAutostartModel, on);
    g_autostartShown = true;
}

// Checkbox pressed: toggles the flag file. The Parcel is not read (its layout for checkboxes is not confirmed), the
// file is the state, and the checkbox is set from it afterwards.
bool onAutostartToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    bool on = autostartOn();
    flipFlag(kAutostartFlag, "start with the car", true);
    bool now = autostartOn();
    alog("menu: start with the car %s -> %s", on ? "on" : "off", now ? "on" : "off");
    if (g_runApp) showAutostart(g_runApp);
    return true;
}

// ---- save logs to USB ---------------------------------------------------------------------------------------------
bool g_usbLogShown = false;

void showUsbLog(bmw::PluginApp* app) {
    app->updateModel(kUsbLogModel, nbt::usblog::enabled());
    g_usbLogShown = true;
}

// Same pattern as the autostart checkbox: the flag file is the state. The daemon notices within 5 s.
bool onUsbLogToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    bool on = nbt::usblog::enabled();
    if (on) alog("menu: save logs to USB -> off");     // last line into the USB app log
    flipFlag(nbt::usblog::kFlagName, "save logs to USB", true);
    usbLogRecheck();
    char path[192];
    bool now = nbt::usblog::enabled();
    if (now) {
        if (appLogPath(path, sizeof(path))) {
            alog("menu: save logs to USB -> on (%s, %s)", path, NBT_AAD_APP_VERSION);
            char v[96];
            nbt::huVersion(v, sizeof(v));
            alog("HU software / nav version: %s", v);
        }
        else alog("menu: save logs to USB -> on, no USB stick found under /mnt yet (checked every %ld s)", kUsbLogRecheckS);
    }
    if (g_runApp) showUsbLog(g_runApp);
    return true;
}

// ---- "Show iDrive warnings" ---------------------------------------------------------------------------------------
bool g_warningsShown = false;

void showWarnings(bmw::PluginApp* app) {
    app->updateModel(kWarnModel, warningsOn());
    g_warningsShown = true;
}

bool onWarningsToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    bool on = warningsOn();
    flipFlag(kWarnFlag, "show iDrive warnings", false);
    bool now = warningsOn();
    alog("menu: show iDrive warnings %s -> %s%s", on ? "on" : "off", now ? "on" : "off",
         now ? " (a visible iDrive context now steps Android Auto aside for good)" : " (context is only logged)");
    if (g_runApp) showWarnings(g_runApp);
    return true;
}

// ---- MENU key opens iDrive ----------------------------------------------------------------------------------------
bool g_driveModeShown = false;

void showDriveMode(bmw::PluginApp* app) {
    app->updateModel(kDriveModeModel, driveModeOn());
    g_driveModeShown = true;
}

bool onDriveModeToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    bool on = driveModeOn();
    flipFlag(kDriveModeFlag, "show driving mode", false);
    bool now = driveModeOn();
    alog("menu: show driving mode changes %s -> %s", on ? "on" : "off", now ? "on" : "off");
    if (g_runApp) showDriveMode(g_runApp);
    return true;
}

// ---- Turn arrows in cluster/HUD ------------------------------------------------------------------------------------
bool g_kombiNavShown = false;
bool kombiNavOn() { return nbt::flagSet(kKombiNavFlag); }

void showKombiNav(bmw::PluginApp* app) {
    app->updateModel(kKombiNavModel, kombiNavOn());
    g_kombiNavShown = true;
}

bool onKombiNavToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    bool on = kombiNavOn();
    flipFlag(kKombiNavFlag, "cluster/HUD arrows", true);
    bool now = kombiNavOn();
    alog("menu: turn arrows in cluster/HUD %s -> %s", on ? "on" : "off", now ? "on" : "off");
    if (g_runApp) showKombiNav(g_runApp);
    return true;
}

// ---- Android Auto over USB -------------------------------------------------------------------------------
bool g_usbAaShown = false;
bool usbAaOn() { return nbt::flagSet(kUsbAaFlag); }

void showUsbAa(bmw::PluginApp* app) {
    app->updateModel(kUsbAaModel, usbAaOn());
    g_usbAaShown = true;
}

bool onUsbAaToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    bool on = usbAaOn();
    flipFlag(kUsbAaFlag, "Android Auto over USB", true);
    bool now = usbAaOn();
    alog("menu: Android Auto over USB %s -> %s (applies at the next Start / Restart; NBT_USB in nbt-aad.env wins)",
         on ? "on" : "off", now ? "on" : "off");
    if (g_runApp) showUsbAa(g_runApp);
    return true;
}

// ---- Use Phone GPS / Use WiFi Direct Network (rhmiapp-44) ---------------------------------------------------------
// Flip a checkbox flag (flipFlag) and log it. Returns the new state.
bool toggleFlagFile(const char* name, const char* what) {
    bool on = nbt::flagSet(name);
    flipFlag(name, what, true);
    bool now = nbt::flagSet(name);
    alog("menu: %s %s -> %s (applies at the next Start / Restart)", what, on ? "on" : "off", now ? "on" : "off");
    return now;
}

bool g_phoneGpsShown = false;
bool phoneGpsOn() { return nbt::flagSet(kPhoneGpsFlag); }
void showPhoneGps(bmw::PluginApp* app) {
    app->updateModel(kPhoneGpsModel, phoneGpsOn());
    g_phoneGpsShown = true;
}
bool onPhoneGpsToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kPhoneGpsFlag, "Use Phone GPS (NBT_PHONE_GPS in nbt-aad.env wins)");
    if (g_runApp) showPhoneGps(g_runApp);
    return true;
}

bool g_wfdOnlyShown = false;
bool wfdOnlyOn() { return nbt::flagSet(kWfdOnlyFlag); }
void showWfdOnly(bmw::PluginApp* app) {
    app->updateModel(kWfdOnlyModel, wfdOnlyOn());
    g_wfdOnlyShown = true;
}
bool onWfdOnlyToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kWfdOnlyFlag, "Use WiFi Direct Network (own password; NBT_ALT_WIFI in nbt-aad.env wins)");
    if (g_runApp) showWfdOnly(g_runApp);
    return true;
}

// ---- Use Native Audio instead of Bluetooth / Native Functionality Media Controls Restore (rhmiapp-45) -----------------
bool g_nativeAudioShown = false;
bool nativeAudioOn() { return nbt::flagSet(kNativeAudioFlag); }
void showNativeAudio(bmw::PluginApp* app) {
    app->updateModel(kNativeAudioModel, nativeAudioOn());
    g_nativeAudioShown = true;
}
bool onNativeAudioToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kNativeAudioFlag,
                   "Use Native Audio instead of Bluetooth (NBT_AUDIO_MODE / NBT_AUDIO_BT in nbt-aad.env win)");
    if (g_runApp) showNativeAudio(g_runApp);
    return true;
}

// Native audio (browser mode) is the daemon's effective audio path: NBT_AUDIO_MODE in nbt-aad.env, then NBT_AUDIO_BT,
// then the "Use Native Audio instead of Bluetooth" checkbox. Same precedence as audio/config.hpp::audioModeSetting()
// and nbt_env.hpp::nativeAudioActiveSetting() (both host-tested, the pair pinned against each other in
// tests/test_audio_config.cpp); this app links no daemon code, so it reads the env file itself.
bool pluginNativeAudioActive() {
    char mode[24] = "";
    envFileText("NBT_AUDIO_MODE", mode, sizeof(mode));
    if (mode[0]) {
        if (!strcmp(mode, "browser")) return true;
        if (!strcmp(mode, "bt") || !strcmp(mode, "a2i")) return false;
    }
    if (envFileFlag("NBT_AUDIO_BT") >= 0) return false;   // bt (1) or a2i (0): never browser
    return nbt::flagSet(kNativeAudioFlag);
}

bool g_lciMediaShown = false;
bool lciMediaOn() { return nbt::flagSet(kLciMediaFlag); }
void showLciMedia(bmw::PluginApp* app) {
    // With native audio the restore is always on in the daemon (an explicit NBT_LCI_MEDIA in nbt-aad.env still wins),
    // so the row is hidden: there is nothing left to choose, and in that mode iDrive's own media keys never reach the
    // phone, so an unticked box would only look like a broken radio. In Bluetooth mode the row works exactly as before.
    const bool native = pluginNativeAudioActive();
    app->updateModel(kLciMediaModel, native ? true : lciMediaOn());
    bmw::Parcel visible(!native);
    app->setProperty(kLciMediaCheckbox, kPropVisible, visible);
    g_lciMediaShown = true;
}
// ---- Firewall (pf_aa) rows (rhmiapp-47) ------------------------------------------------------------------------
// One operation at a time. Row text: label -> working text (busy ring) -> result (-> second result) -> label again.
enum PfOp { kPfInstall = 0, kPfCheck = 1, kPfUninstall = 2 };
int g_pfOp = -1;                  // the row whose operation is running or whose result is showing, -1 = none
pid_t g_pfPid = 0;                // its nbt-aad --pf-* process
time_t g_pfStart = 0;
unsigned g_pfNext = 0;            // a second result text to show at g_pfNextMs (0 = none)
uint32_t g_pfNextMs = 0;
uint32_t g_pfLabelMs = 0;         // when the row goes back to its label (0 = not scheduled)

void pfRowText(bmw::PluginApp* app, int op, unsigned text, bool busy) {
    if (!app || op < 0) return;
    bmw::TextID t(text);
    app->updateModel(kPfRowModel[op], t);
    bmw::Parcel p(busy);
    app->setProperty(kPfRowButton[op], kPropWaiting, p);
}

// nbt-aad carries pf_aa (v1.9.44+): its binary holds the embedded banner text. Read on each press; ~1 MB.
bool daemonHasPfAa() {
    FILE* f = fopen(nbt::daemonPath(), "rb");
    if (!f) return false;
    static char buf[65536 + 32];
    const size_t m = strlen(kPfAaEmbedMark);
    size_t keep = 0;
    bool found = false;
    for (;;) {
        size_t got = fread(buf + keep, 1, sizeof(buf) - 32 - keep, f);
        if (!got) break;
        size_t len = keep + got;
        for (size_t i = 0; i + m <= len && !found; ++i)
            if (buf[i] == kPfAaEmbedMark[0] && !memcmp(buf + i, kPfAaEmbedMark, m)) found = true;
        if (found) break;
        keep = len < m - 1 ? len : m - 1;               // a match may straddle two reads
        memmove(buf, buf + len - keep, keep);
    }
    fclose(f);
    return found;
}

void startPfOp(int op) {
    static const char* const kNames[3] = { "Install PF Rules", "Check PF Rules", "Uninstall PF Rules" };
    if (g_pfPid > 0) {
        alog("menu: %s ignored: %s is still running", kNames[op], kNames[g_pfOp]);
        return;
    }
    if (g_pfOp >= 0 && g_pfOp != op) pfRowText(g_runApp, g_pfOp, kPfRowLabel[g_pfOp], false);   // old result off
    g_pfOp = op;
    g_pfNext = 0;
    g_pfLabelMs = 0;
    if (!daemonHasPfAa()) {
        alog("menu: %s: %s has no pf_aa built in (older than v1.9.44): update nbt-aad", kNames[op], nbt::daemonPath());
        pfRowText(g_runApp, op, kTxtPfFailed, false);
        g_pfLabelMs = nowMs() + 8000;
        return;
    }
    char* argv[4];
    argv[0] = const_cast<char*>(nbt::daemonPath());
    argv[1] = const_cast<char*>(op == kPfInstall ? "--pf-install" : op == kPfCheck ? "--pf-check" : "--pf-uninstall");
    argv[2] = op == kPfCheck ? NULL : const_cast<char*>("--load");
    argv[3] = NULL;
    // The HMI's LD_PRELOAD (graphics libraries) is no use to pf_aa, pfctl or mount.
    char* envp[96];
    int ne = 0;
    static char path[] = "PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/os/bin:/opt/sys/bin";
    envp[ne++] = path;
    for (char** e = environ; e && *e && ne < 95; ++e) {
        if (!strncmp(*e, "LD_PRELOAD=", 11) || !strncmp(*e, "PATH=", 5)) continue;
        envp[ne++] = *e;
    }
    envp[ne] = NULL;
    int in = open("/dev/null", O_RDONLY);
    int out = open(kPfAaOut, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    pid_t pid = -1;
    if (in >= 0 && out >= 0) {
        posix_spawn_file_actions_t fa;
        posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_adddup2(&fa, in, 0);
        posix_spawn_file_actions_adddup2(&fa, out, 1);
        posix_spawn_file_actions_adddup2(&fa, out, 2);
        if (posix_spawn(&pid, nbt::daemonPath(), &fa, NULL, argv, envp) != 0) pid = -1;
        posix_spawn_file_actions_destroy(&fa);
    }
    int err = errno;
    if (in >= 0) close(in);
    if (out >= 0) close(out);
    if (pid <= 0) {
        alog("menu: %s: cannot start %s %s (errno %d)", kNames[op], nbt::daemonPath(), argv[1], err);
        pfRowText(g_runApp, op, kTxtPfFailed, false);
        g_pfLabelMs = nowMs() + 8000;
        return;
    }
    g_pfPid = pid;
    g_pfStart = time(NULL);
    alog("menu: %s -> %s %s%s (pid %d)", kNames[op], nbt::daemonPath(), argv[1], argv[2] ? " --load" : "", (int)pid);
    pfRowText(g_runApp, op, op == kPfInstall ? kTxtPfWriting : op == kPfCheck ? kTxtPfChecking : kTxtPfRemoving, true);
}

bool onPfInstallRow(void*, const bmw::Parcel&) { startPfOp(kPfInstall); return true; }
bool onPfCheckRow(void*, const bmw::Parcel&) { startPfOp(kPfCheck); return true; }
bool onPfUninstallRow(void*, const bmw::Parcel&) { startPfOp(kPfUninstall); return true; }

// Status poll: the process ended -> its output into the app log, the row shows the outcome; timed text changes.
// pf_aa exit codes: 0 done (with --load: the running filter is as intended), 8 written but not active, --check:
// 0 in place and active, 9 in place but not active, 7 missing; anything else failed.
void servicePfOps(bmw::PluginApp* app) {
    const uint32_t now = nowMs();
    if (g_pfPid > 0) {
        // The HMI ignores SIGCHLD, so the system reaps our child and waitpid() fails at once with ECHILD: the process
        // is finished only when it no longer exists (kill 0 -> ESRCH); its result is its last line, "pf_aa-exit: N".
        int st = 0;
        pid_t r = waitpid(g_pfPid, &st, WNOHANG);
        bool gone = r == g_pfPid || (r < 0 && kill(g_pfPid, 0) < 0 && errno == ESRCH);
        bool timedOut = !gone && time(NULL) - g_pfStart > 60;
        if (!gone && !timedOut) return;
        FILE* f = fopen(kPfAaOut, "r");
        char line[200];
        int n = 0, marker = -1;
        bool haveMarker = false;
        while (f && fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (!strncmp(line, "pf_aa-exit: ", 12)) { marker = atoi(line + 12); haveMarker = true; continue; }
            if (line[0] && n < 80) { alog("pf_aa: %s", line); ++n; }
        }
        if (f) fclose(f);
        int rc = (r == g_pfPid && WIFEXITED(st)) ? WEXITSTATUS(st) : haveMarker ? marker : -1;
        if (timedOut) alog("pf_aa (pid %d) still running after 60 s: no longer waiting for it", (int)g_pfPid);
        else if (r != g_pfPid && !haveMarker) alog("pf_aa (pid %d) ended without a result line", (int)g_pfPid);
        g_pfPid = 0;
        unsigned first = kTxtPfFailed, second = 0;
        if (g_pfOp == kPfInstall) {
            if (rc == 0) { first = kTxtPfWritten; second = kTxtPfActive; }
            else if (rc == 8) { first = kTxtPfWritten; second = kTxtPfNotActive; }
        } else if (g_pfOp == kPfUninstall) {
            if (rc == 0) { first = kTxtPfRemoved; second = kTxtPfStockOff; }
            else if (rc == 8) { first = kTxtPfRemoved; second = kTxtPfNotActive; }
        } else {
            first = rc == 0 ? kTxtPfInPlace : rc == 9 ? kTxtPfInPlaceIdle : rc == 7 ? kTxtPfMissing : kTxtPfFailed;
        }
        alog("pf_aa exit %d: row shows text %u%s", rc, first, second ? " then a second result" : "");
        pfRowText(app, g_pfOp, first, false);
        if (second) { g_pfNext = second; g_pfNextMs = now + 2000; g_pfLabelMs = now + 12000; }
        else g_pfLabelMs = now + 10000;
        return;
    }
    if (g_pfNext && (int32_t)(now - g_pfNextMs) >= 0) {
        pfRowText(app, g_pfOp, g_pfNext, false);
        g_pfNext = 0;
    }
    if (g_pfLabelMs && (int32_t)(now - g_pfLabelMs) >= 0 && g_pfOp >= 0) {
        pfRowText(app, g_pfOp, kPfRowLabel[g_pfOp], false);
        g_pfLabelMs = 0;
        g_pfOp = -1;
    }
}

// ---- "Restart iDrive" row (raAction 490) ---------------------------------------------------------------------------
// Reboots the head unit through its own OnOff manager: `OnOffDSICommander ecureset` asks
// PowerStateController.DSYSReset for an ECUReset, which the OnOff component turns into its planned shutdown
// (persistency flush, ordered stop of HMI/media/nav/connectivity, audio mute) before its V850 resets the unit.
// Only this head unit is reset (docs/idrive-reboot.md has the strings and the alternatives).
//
// Two presses, kConfirmWindowS apart at most (nbt::idrivereboot, host-tested). Then: 'quit' to nbt-aad (the
// Force Stop path, so its settings files are closed), wait until it is gone, sync(), and spawn the tool with a
// clean environment (the HMI's LD_PRELOAD breaks non-graphics tools, as it does for pf_aa). The plugin is the
// right place for it: the daemon has to be gone before the reset, and the row, the confirmation state and the
// gear all live here. The tool only has to deliver one DSI request, so HmiMain3D going down a moment later is
// harmless.
const char* const kIrebootTools[2] = { "/opt/car/bin/OnOffDSICommander", "/opt/core/bin/OnOffDSICommander" };
const char* const kIrebootOut = "/dev/shmem/nbt-aad-reboot.log";
void bootGuardReset(const char* why);   // defined below with the guard (an intentional reboot resets it)
long      g_irebootArmedAt = 0;        // wall clock of the first press (0 = not armed)
pid_t     g_irebootPid = 0;            // the OnOffDSICommander we started
int       g_irebootStage = 0;          // 0 idle, 2 tool running, 3 tool finished with an error
bool      g_irebootWanted = false;     // confirmed: run it as soon as nbt-aad is gone
uint32_t  g_irebootDoneMs = 0;         // when the row goes back to its label after a failure

void irebootRowText(unsigned text, bool busy) {
    if (!g_runApp) return;
    bmw::TextID t(text);
    g_runApp->updateModel(kIrebootRowModel, t);
    bmw::Parcel p(busy);
    g_runApp->setProperty(kIrebootButton, kPropWaiting, p);
}

// SwdlMaster/SwdlSlave running = a software update owns the unit. An ECU reset in the middle of it aborts the
// update; the OnOff plan is not meant to run in KISU/SWDL mode. /proc/<pid>/exefile is what the daemon uses too
// (src/mmr_launch.cpp); a unit without procfs finds nothing and the gear guard alone applies (logged).
bool updateRunning() {
    DIR* d = opendir("/proc");
    if (!d) { alog("reboot iDrive: /proc not readable: update check skipped"); return false; }
    bool found = false;
    struct dirent* de;
    while (!found && (de = readdir(d)) != NULL) {
        char* end = NULL;
        long pid = strtol(de->d_name, &end, 10);
        if (pid <= 0 || !end || *end) continue;
        char p[48];
        snprintf(p, sizeof(p), "/proc/%ld/exefile", pid);
        FILE* f = fopen(p, "r");
        if (!f) continue;
        char exe[200] = "";
        if (fgets(exe, sizeof(exe), f)) {
            if (strstr(exe, "SwdlMaster") || strstr(exe, "SwdlSlave")) found = true;
        }
        fclose(f);
    }
    closedir(d);
    return found;
}

void irebootSpawnTool() {
    const char* tool = NULL;
    for (int i = 0; i < 2 && !tool; ++i)
        if (access(kIrebootTools[i], X_OK) == 0) tool = kIrebootTools[i];
    if (!tool) {
        alog("reboot iDrive: no OnOffDSICommander in /opt/car/bin or /opt/core/bin: not restarting");
        g_irebootWanted = false;
        g_irebootStage = 3;
        g_irebootDoneMs = nowMs() + 10000;
        irebootRowText(kTxtPfFailed, false);
        return;
    }
    sync();                                       // our settings and logs are on the medium before the unit goes
    bootGuardReset("restart iDrive");             // an intentional reboot is not a bootloop; same as menu Start
    char* argv[3];
    argv[0] = const_cast<char*>(tool);
    argv[1] = const_cast<char*>("ecureset");
    argv[2] = NULL;
    static char envPath[] = "PATH=/bin:/usr/bin:/sbin:/usr/sbin:/opt/sys/bin:/opt/car/bin:/opt/core/bin";
    static char envLibs[] = "LD_LIBRARY_PATH=/opt/car/lib:/opt/core/lib:/opt/sys/lib:/opt/os/lib:/boot/lib:/lib:/usr/lib";
    char* envp[96];
    int ne = 0;
    envp[ne++] = envPath;
    envp[ne++] = envLibs;
    for (char** e = environ; e && *e && ne < 94; ++e) {
        if (!strncmp(*e, "LD_PRELOAD=", 11) || !strncmp(*e, "PATH=", 5) || !strncmp(*e, "LD_LIBRARY_PATH=", 16)) continue;
        envp[ne++] = *e;
    }
    envp[ne] = NULL;
    int in = open("/dev/null", O_RDONLY);
    int out = open(kIrebootOut, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    pid_t pid = -1;
    if (in >= 0 && out >= 0) {
        posix_spawn_file_actions_t fa;
        posix_spawn_file_actions_init(&fa);
        posix_spawn_file_actions_adddup2(&fa, in, 0);
        posix_spawn_file_actions_adddup2(&fa, out, 1);
        posix_spawn_file_actions_adddup2(&fa, out, 2);
        if (posix_spawn(&pid, tool, &fa, NULL, argv, envp) != 0) pid = -1;
        posix_spawn_file_actions_destroy(&fa);
    }
    int err = errno;
    if (in >= 0) close(in);
    if (out >= 0) close(out);
    if (pid <= 0) {
        alog("reboot iDrive: cannot start %s ecureset (errno %d)", tool, err);
        g_irebootWanted = false;
        g_irebootStage = 3;
        g_irebootDoneMs = nowMs() + 10000;
        irebootRowText(kTxtPfFailed, false);
        return;
    }
    g_irebootPid = pid;
    g_irebootStage = 2;
    alog("reboot iDrive: %s ecureset started (pid %d); nbt-aad stopped first, filesystems synced", tool, (int)pid);
}

// Status poll: the confirmation window, the step after nbt-aad is gone, and the tool's failure path.
void serviceIreboot() {
    const uint32_t now = nowMs();
    if (g_irebootArmedAt && !g_irebootWanted && g_irebootStage == 0
        && (long)time(NULL) - g_irebootArmedAt > nbt::idrivereboot::kConfirmWindowS) {
        g_irebootArmedAt = 0;
        alog("reboot iDrive: confirmation window expired; the row is back to its label");
        irebootRowText(54, false);
    }
    if (g_irebootWanted && g_irebootStage == 0 && g_stopPid == 0)
        irebootSpawnTool();
    if (g_irebootStage == 2 && g_irebootPid > 0 && !pidAlive((int)g_irebootPid)) {
        // The unit is going down on success, so this is usually reached only on a failure (no DSI connection,
        // tool refused). Its output is the only place that says why.
        g_irebootStage = 3;
        g_irebootDoneMs = now + 10000;
        alog("reboot iDrive: OnOffDSICommander exited without resetting the unit; its output:");
        FILE* f = fopen(kIrebootOut, "r");
        char line[200];
        int n = 0;
        while (f && fgets(line, sizeof(line), f) && n < 40) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0]) { alog("OnOffDSICommander: %s", line); ++n; }
        }
        if (f) fclose(f);
        g_irebootPid = 0;
        g_irebootWanted = false;
        irebootRowText(kTxtPfFailed, false);
        return;
    }
    if (g_irebootStage == 3 && g_irebootDoneMs && (int32_t)(now - g_irebootDoneMs) >= 0) {
        g_irebootStage = 0;
        g_irebootDoneMs = 0;
        irebootRowText(54, false);
    }
}

bool onIrebootRow(void*, const bmw::Parcel&) {
    alog("menu: Restart iDrive (raAction %u)", kActIreboot);
    if (g_irebootWanted || g_irebootStage != 0) {
        alog("reboot iDrive: ignored, a restart is already in progress");
        return true;
    }
    nbt::idrivereboot::Press p;
    p.armed = g_irebootArmedAt != 0;
    p.armedAtS = g_irebootArmedAt;
    p.nowS = (long)time(NULL);
    p.gear = g_lastGear;
    p.updateActive = updateRunning();
    p.busy = g_stopPid != 0;
    switch (nbt::idrivereboot::decide(p)) {
    case nbt::idrivereboot::kRefuseBusy:
        alog("reboot iDrive: refused, a stop/restart is already running");
        break;
    case nbt::idrivereboot::kRefuseUpdate:
        alog("reboot iDrive: refused, a software update is running (SwdlMaster): finish or abort it first");
        irebootRowText(kTxtPfFailed, false);
        g_irebootDoneMs = nowMs() + 10000;
        g_irebootStage = 3;
        break;
    case nbt::idrivereboot::kRefuseMoving:
        g_irebootArmedAt = 0;
        irebootRowText(kTxtPfFailed, false);
        g_irebootDoneMs = nowMs() + 10000;
        g_irebootStage = 3;
        alog("reboot iDrive: refused, the car is moving (gear %d): stop and select P or N", g_lastGear);
        break;
    case nbt::idrivereboot::kArm:
        g_irebootArmedAt = p.nowS > 0 ? p.nowS : 1;
        irebootRowText(55, false);
        alog("reboot iDrive: armed (gear %d); press again within %ld s to restart the head unit",
             g_lastGear, nbt::idrivereboot::kConfirmWindowS);
        break;
    case nbt::idrivereboot::kExecute:
        g_irebootArmedAt = 0;
        g_irebootWanted = true;
        irebootRowText(56, true);
        alog("reboot iDrive: confirmed (gear %d, no update running): stopping nbt-aad, then OnOffDSICommander ecureset",
             g_lastGear);
        beginStop(false);                          // the Force Stop path: 'quit', then SIGTERM/SIGKILL if it hangs
        break;
    }
    return true;
}

bool onLciMediaToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    if (pluginNativeAudioActive()) {   // the row is hidden then; nothing a press could change
        alog("settings: \"Native Functionality Media Controls Restore\" press ignored (native audio: always on)");
        return true;
    }
    toggleFlagFile(kLciMediaFlag, "Native Functionality Media Controls Restore (NBT_LCI_MEDIA in nbt-aad.env wins)");
    if (g_runApp) showLciMedia(g_runApp);
    return true;
}

bool g_cpCompatShown = false;
bool cpCompatOn() { return nbt::flagSet(kCpCompatFlag); }
void showCpCompat(bmw::PluginApp* app) {
    app->updateModel(kCpCompatModel, cpCompatOn());
    g_cpCompatShown = true;
}
bool onCpCompatToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kCpCompatFlag,
                   "CarPlay compatibility (applies at the next Start / Restart; NBT_CP_COMPAT in nbt-aad.env wins)");
    if (g_runApp) showCpCompat(g_runApp);
    return true;
}

bool g_menuIdriveShown = false;
bool menuIdriveOn() { return nbt::flagSet(kMenuIdriveFlag); }

void showMenuIdrive(bmw::PluginApp* app) {
    app->updateModel(kMenuIdriveModel, menuIdriveOn());
    g_menuIdriveShown = true;
}

bool onMenuIdriveToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    bool on = menuIdriveOn();
    flipFlag(kMenuIdriveFlag, "MENU opens iDrive", true);
    bool now = menuIdriveOn();
    alog("menu: MENU key opens iDrive %s -> %s (%s)", on ? "on" : "off", now ? "on" : "off",
         now ? "MENU minimizes Android Auto" : "MENU opens Android Auto's menu");
    if (g_runApp) showMenuIdrive(g_runApp);
    return true;
}

// ---- "Start automatically" bootloop guard -------------------------------------------------------------------------
// A tester's head unit reset 5 times in a row (2026-10-29): each boot autostarted nbt-aad, the phone connected and the
// unit reset again. Each autostart is recorded (wall-clock seconds, persistent flash file); after kBootGuardMax of them
// within kBootGuardWindowS the autostart is skipped. The daemon deletes the file on a clean exit and after 10 min of
// uptime, so normal drives never add up; menu Start deletes it too, and so does this app once it has stayed up
// kSettledS after an autostart. Ignition off/on within ~10 min keeps the unit up (no new boot), so 3 cold boots in
// 15 min only happen when something resets the unit. With the RTC unset (1980, common at boot: issue #84) the stamps
// have no age, so the file counts boots with no window (boot_guard.hpp); rhmiapp-20..31 skipped counting there and
// the guard never tripped on those cars.
const char* const kBootGuardName = "bootguard";   // in the data dir
const int  kBootGuardMax = 3;
const long kBootGuardWindowS = 15 * 60;

// true = autostart may go ahead (and this boot is recorded).
bool bootGuardAllows() {
    time_t now = time(NULL);
    if (!nbt::bootguard::clockValid((long)now))
        alog("bootloop guard: wall clock not set (%ld): counting boots with no time window", (long)now);
    long raw[8], t[8];
    int nr = 0;
    const nbt::FilePath guard = nbt::dataFile(kBootGuardName);
    FILE* f = fopen(guard.c_str(), "r");
    if (f) {
        long v;
        while (nr < 8 && fscanf(f, "%ld", &v) == 1) raw[nr++] = v;
        fclose(f);
    }
    int n = nbt::bootguard::recent(raw, nr, (long)now, kBootGuardWindowS, t, 8);
    if (!nbt::bootguard::allows(n, kBootGuardMax)) {
        alog("start with the car: SKIPPED by the bootloop guard: the head unit restarted %d times within %ld min while "
             "nbt-aad was starting with it. Start it from this menu (that resets the guard); send both USB logs.",
             n, kBootGuardWindowS / 60);
        return false;
    }
    if (nbt::packaged()) nbt::makeDataDir();             // a hand install never made /var/opt/aa here
    f = fopen(guard.c_str(), "w");
    if (!f) {
        alog("bootloop guard: cannot write %s (errno %d): not counting this boot", guard.c_str(), errno);
        return true;
    }
    int from = n >= kBootGuardMax ? n - kBootGuardMax + 1 : 0;
    for (int i = from; i < n; ++i) fprintf(f, "%ld\n", t[i]);
    fprintf(f, "%ld\n", (long)now);
    fflush(f);
    fsync(fileno(f));                                    // must survive the very reset it is counting
    fclose(f);
    if (n) alog("bootloop guard: autostart %d of %d allowed within %ld min", n + 1, kBootGuardMax, kBootGuardWindowS / 60);
    return true;
}

void bootGuardReset(const char* why) {
    if (unlink(nbt::dataFile(kBootGuardName).c_str()) == 0) alog("bootloop guard reset (%s)", why);
}

// Monotonic seconds of the autostart (0 = none this HMI run). A reset loop restarts the HMI within a minute or two, so
// still being here kSettledS later means this boot was fine: clear the guard, even if the daemon has stopped since.
long g_autostartMono = 0;

void serviceBootGuardSettle() {
    if (!g_autostartMono || monoSec() - g_autostartMono < nbt::bootguard::kSettledS) return;
    g_autostartMono = 0;
    bootGuardReset("up 5 min after start with the car");
}

// From the status poll: once, kAutostartDelayS after onInit.
void serviceAutostart() {
    if (g_autostartDone || !g_initTime || time(NULL) - g_initTime < kAutostartDelayS) return;
    g_autostartDone = true;
    if (!autostartOn()) return;
    DaemonState d = readDaemonState();
    if (d.pid == 0) d = readDaemonState(true);          // once per boot, before launching: a real answer
    if (d.pid != 0) { alog("start with the car: nbt-aad already running (pid %d)", d.pid); return; }
    if (!bootGuardAllows()) return;
    const nbt::FilePath flag = nbt::dataFile(kAutostartFlag), manual = nbt::appFile(kAutostartFlag);
    alog("start with the car: launching nbt-aad (%s)", fileExists(flag.c_str()) ? flag.c_str() : manual.c_str());
    pid_t pid = launchDaemon();
    if (pid > 0) {
        g_autostartPid = pid;                             // wait for this daemon's first projection
        g_autostartMenuTries = 0;
    }
    g_autostartMono = monoSec();
    if (!g_autostartMono) g_autostartMono = 1;
}

// Return true while the automatic launch is waiting to hand focus to the regular state-13 hold.
bool serviceAutostartHandoff(bmw::PluginApp* app, const DaemonState& d, bool connected) {
    if (!g_autostartPid) return false;
    if (!holdEnabled() || (d.pid > 0 && d.pid != g_autostartPid) || !pidAlive(g_autostartPid)) {
        g_autostartPid = 0;
        return false;
    }
    if (d.pid != g_autostartPid || !connected || !d.overlay ||
        pdcOwnsScreen() || callActive()) return true;

    if (!inOurMenu() && !g_aaFocused) {
        // Event 53 opens our app. Give iDrive a poll to report menu focus before asking for state 13.
        if (g_autostartMenuTries < 3) {
            ++g_autostartMenuTries;
            app->triggerEvent(kEvOpenMenu);
            alog("autostart: connected, event %u -> our menu (try %u)", kEvOpenMenu, g_autostartMenuTries);
            return true;
        }
        alog("autostart: menu focus unconfirmed, trying state %u directly", kAaState);
    }
    g_autostartPid = 0;
    g_prevOverlay = 0;                                   // run the normal initial hold and its retries
    return false;
}

// ---- Version page, Cluster map profile and Show directions pages ------------------------------------------------
bool g_navApproachShown = false;
bool g_kombiVideoShown = false;
void showKombiVideo(bmw::PluginApp* app) {
#ifdef NBT_CLUSTER_VIDEO
    const aa_cluster::MapProfile selected = aa_cluster::map_setting();
    app->updateModel(1500, selected == aa_cluster::MapOff);
    app->updateModel(1501, selected == aa_cluster::MapAutomatic);
    app->updateModel(1502, selected == aa_cluster::MapJ29);
    app->updateModel(1503, selected == aa_cluster::MapG30);
    app->updateModel(1523, selected == aa_cluster::MapSixwbNbt);
    app->updateModel(1519, selected == aa_cluster::MapSixwb);
    app->updateModel(1515, selected == aa_cluster::MapRollsHud);
#else
    bmw::Parcel hidden(false);
    app->setProperty(kKombiVideoRow, 3, hidden);
#endif
    g_kombiVideoShown = true;
}

template<aa_cluster::MapProfile choice>
bool onMapProfilePick(void*, const bmw::Parcel&) {
#ifdef NBT_CLUSTER_VIDEO
    if (!aa_cluster::setting_write(choice))
        alog("menu: could not save cluster map profile");
    if (g_app) showKombiVideo(g_app);
#endif
    return true;
}

bool onMapProfileFocus(void*, const bmw::Parcel& p) {
    bool focused = false;
    p.readBool(focused);
    if (focused && g_app) showKombiVideo(g_app);
    return true;
}
// The Show directions choice as an index into kNavApproachValues: the page's word, else the older checkbox's flag
// as "At any distance", else idrive (nbt-aad's default). nbt-aad.env is not looked at: it wins in nbt-aad, as it
// does over every row on these pages.
int navApproachChoice() {
    char v[16];
    const bool fileSet = nbt::flagText(nbt::kNavApproachFileName, v, sizeof(v));
    const char* w = nbt::navApproachMenuChoice(NULL, NULL, fileSet ? v : NULL, nbt::flagSet(kAnyDistFlag));
    for (int i = 0; w && i < kNavApproachCount; ++i) if (!strcmp(w, kNavApproachValues[i])) return i;
    return 0;
}
void showNavApproach(bmw::PluginApp* app) {
    const int sel = navApproachChoice();
    for (int i = 0; i < kNavApproachCount; ++i) app->updateModel(kNavApproachModels[i], i == sel);
    g_navApproachShown = true;
}
bool g_noLogShown = false;
bool noLogOn() { return nbt::flagSet(kNoLogFlag) || loggingOff(); }
void showNoLog(bmw::PluginApp* app) { app->updateModel(kNoLogModel, noLogOn()); g_noLogShown = true; }
bool onNoLogToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kNoLogFlag,
                   "Disable logging (performance test; NBT_NO_LOG in nbt-aad.env wins)");
    resetLoggingOff();                                   // the cached answer is stale after the flags changed
    if (g_runApp) showNoLog(g_runApp);
    return true;
}

bool btAutoSourceOn() { return !nbt::flagSet(kNoBtAutoSourceFlag); }
void showBtAutoSource(bmw::PluginApp* app) {
    app->updateModel(kBtAutoSourceModel, btAutoSourceOn());
}
bool onBtAutoSourceToggle(void*, const bmw::Parcel&) {
    toggleFlagFile(kNoBtAutoSourceFlag,
                   "Disable automatic Bluetooth media source selection");
    if (g_runApp) showBtAutoSource(g_runApp);
    return true;
}

bool speechBtOn() { return nbt::flagSet(kSpeechBtFlag); }
bool g_speechBtShown = false;
void showSpeechBt(bmw::PluginApp* app) {
    app->updateModel(kSpeechBtModel, speechBtOn());
    g_speechBtShown = true;
}
bool onSpeechBtToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kSpeechBtFlag,
                   "Prompts on car radio (Bluetooth beta: nav prompter + eSRC_NAV_AUTO; NBT_SPEECH_BT in nbt-aad.env wins)");
    if (g_runApp) showSpeechBt(g_runApp);
    return true;
}

bool g_kombiMediaShown = false;
bool kombiMediaOn() { return nbt::flagSet(kKombiMediaFlag); }
void showKombiMedia(bmw::PluginApp* app) {
    app->updateModel(kKombiMediaModel, kombiMediaOn());
    g_kombiMediaShown = true;
}
bool onKombiMediaToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kKombiMediaFlag,
                   "Song title in gauge cluster (NBT_KOMBI_MEDIA in nbt-aad.env wins; nbt-aad reads it every second)");
    if (g_runApp) showKombiMedia(g_runApp);
    return true;
}
bool g_kombiClockShown = false;
bool kombiClockOn() { return nbt::flagSet(kKombiClockFlag); }
void showKombiClock(bmw::PluginApp* app) {
    app->updateModel(kKombiClockModel, kombiClockOn());
    g_kombiClockShown = true;
}
bool onKombiClockToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kKombiClockFlag,
                   "Day and time in gauge cluster when no song plays (NBT_KOMBI_CLOCK in nbt-aad.env wins; nbt-aad "
                   "reads it every second)");
    if (g_runApp) showKombiClock(g_runApp);
    return true;
}
bool g_kombiCardShown = false;
void showKombiCard(bmw::PluginApp* app) {
    app->updateModel(kKombiCardModel, nbt::flagSet(kKombiCardFlag));
    g_kombiCardShown = true;
}
bool onKombiCardToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kKombiCardFlag, "Media card instead of map while no route is up (NBT_KOMBI_CARD in nbt-aad.env wins; "
                                   "nbt-aad reads it every second)");
    if (g_runApp) showKombiCard(g_runApp);
    return true;
}
void showKombiPriority(bmw::PluginApp* app) {
    app->updateModel(kKombiTempsModel, nbt::flagSet(kKombiTempsFlag));
    app->updateModel(kKombiTempsFModel, nbt::flagSet(kKombiTempsFFlag));
    app->updateModel(kKombiCardFirstModel, nbt::flagSet(kKombiCardFirstFlag));
}
bool onKombiTempsToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kKombiTempsFlag, "Temperatures instead of map: oil, coolant, outside; over navigation and media (NBT_KOMBI_TEMPS "
                                    "in nbt-aad.env wins; nbt-aad reads it every second)");
    if (g_runApp) showKombiPriority(g_runApp);
    return true;
}
bool onKombiTempsFToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kKombiTempsFFlag, "Temperatures in Fahrenheit (NBT_KOMBI_TEMPS_UNIT in nbt-aad.env wins)");
    if (g_runApp) showKombiPriority(g_runApp);
    return true;
}
bool onKombiCardFirstToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kKombiCardFirstFlag, "Media card before navigation: the card stays on during a route (NBT_KOMBI_CARD_FIRST in "
                                        "nbt-aad.env wins)");
    if (g_runApp) showKombiPriority(g_runApp);
    return true;
}
void showCardStyle(bmw::PluginApp* app) {
    const bool square = nbt::flagSet(kKombiCardSquareFlag);
    app->updateModel(1551, !square);
    app->updateModel(1552, square);
}
template<bool square>
bool onCardStylePick(void*, const bmw::Parcel&) {
    if (square != nbt::flagSet(kKombiCardSquareFlag)) toggleFlagFile(kKombiCardSquareFlag, "Media card style: square art");
    alog("media card style: %s", square ? "square art" : "minimal");
    if (g_app) showCardStyle(g_app);
    return true;
}
bool onCardStyleFocus(void*, const bmw::Parcel& p) {
    bool focused = false;
    p.readBool(focused);
    if (focused && g_app) showCardStyle(g_app);
    return true;
}
// The Cluster panel page: its boxes re-read their flag files whenever it is entered.
bool onClusterPanelFocus(void*, const bmw::Parcel& p) {
    bool focused = false;
    p.readBool(focused);
    if (focused && g_app) {
        showKombiMedia(g_app);
        showKombiClock(g_app);
        showKombiCard(g_app);
        showKombiPriority(g_app);
    }
    return true;
}

bool g_gestureMuteShown = false;
bool gestureMuteOn() { return nbt::flagSet(kGestureMuteFlag); }
void showGestureMute(bmw::PluginApp* app) {
    app->updateModel(kGestureMuteModel, gestureMuteOn());
    g_gestureMuteShown = true;
}
bool onGestureMuteToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kGestureMuteFlag, "Switch 2 Finger Gesture to Mute (native audio; off = two fingers is next track; "
                                     "nbt-aad reads it at every gesture; NBT_GESTURE_SKIP in nbt-aad.env wins)");
    if (g_runApp) showGestureMute(g_runApp);
    return true;
}

bool g_navPromptOwnShown = false;
bool navPromptMixOn() { return nbt::flagSet(kNavPromptMixFlag); }
void showNavPromptOwn(bmw::PluginApp* app) {
    app->updateModel(kNavPromptOwnModel, navPromptMixOn());
    g_navPromptOwnShown = true;
}
bool onNavPromptOwnToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kNavPromptMixFlag, "Nav prompts mixed into Music (native audio; off = the car's nav prompt channel; "
                                      "nbt-aad reads it at every prompt; NBT_SPEECH_OWN_CHANNEL in nbt-aad.env wins)");
    if (g_runApp) showNavPromptOwn(g_runApp);
    return true;
}

bool g_browserEntShown = false;
void showBrowserEnt(bmw::PluginApp* app) {
    app->updateModel(kBrowserEntModel, nbt::flagSet(kBrowserEntFlag));
    g_browserEntShown = true;
}
bool onBrowserEntToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kBrowserEntFlag, "Disable Entertainment audio source (native audio: ticked = the browser source 0xb8 "
                                    "instead of 0x1d0 via A2I /input_stereo_0; read by nbt-aad at start; NBT_BROWSER_ENT in nbt-aad.env wins)");
    if (g_runApp) showBrowserEnt(g_runApp);
    return true;
}

bool g_ent48kShown = false;
void showEnt48k(bmw::PluginApp* app) {
    app->updateModel(kEnt48kModel, nbt::flagSet(kEnt48kFlag));
    g_ent48kShown = true;
}
bool onEnt48kToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kEnt48kFlag, "Entertainment audio at 48 kHz (native audio: ticked = the A2I input at 48000 Hz, AA media "
                                "not resampled; read by nbt-aad at start; NBT_BROWSER_ENT_RATE in nbt-aad.env wins)");
    if (g_runApp) showEnt48k(g_runApp);
    return true;
}

// The radio tile reads its flag once, when nbt-aad starts; leaving Settings restarts it (kSettingsFlags).
bool g_radioTileShown = false;
bool radioTileOn() { return nbt::flagSet(kRadioTileFlag); }
void showRadioTile(bmw::PluginApp* app) {
    app->updateModel(kRadioTileModel, radioTileOn());
    g_radioTileShown = true;
}
bool onRadioTileToggle(void* /*app*/, const bmw::Parcel& /*args*/) {
    toggleFlagFile(kRadioTileFlag, "Show iDrive radio in Android Auto (DAB and FM in the media tile, channel 18; read by "
                                   "nbt-aad at start; NBT_RADIO_TILE in nbt-aad.env wins either way)");
    if (g_runApp) showRadioTile(g_runApp);
    return true;
}

template <int Which>
bool onNavApproachPick(void*, const bmw::Parcel&) {
    const nbt::FilePath file = nbt::dataFile(nbt::kNavApproachFileName);
    nbt::makeDataDir();
    FILE* f = fopen(file.c_str(), "w");
    if (!f) {
        alog("show directions: cannot write %s (errno %d)", file.c_str(), errno);
    } else {
        fprintf(f, "%s\n", kNavApproachValues[Which]);
        fclose(f);
        alog("show directions: %s (NBT_KOMBI_NAV_APPROACH/_MI in nbt-aad.env win)", kNavApproachValues[Which]);
        // The page's word wins over the older checkbox's flag anyway; removing it keeps one place that says off.
        // Only once the word is saved, so a failed write does not lose an "At any distance" that was ticked.
        const nbt::FilePath anyDist = nbt::dataFile(kAnyDistFlag);
        if (fileExists(anyDist.c_str()) && unlink(anyDist.c_str()) != 0)
            alog("show directions: cannot remove %s (errno %d)", anyDist.c_str(), errno);
    }
    if (g_app) showNavApproach(g_app);      // the tick must move on the press, not on re-entry
    return true;
}
bool onNavApproachFocus(void*, const bmw::Parcel& p) {
    bool focused = false;
    p.readBool(focused);
    if (focused && g_app) showNavApproach(g_app);
    return true;
}

// ---- Display density (DPI) page ----
int dpiSaved() {                                         // the page's number, 0 = none (nbt-aad's default)
    char v[16];
    return nbt::flagText(nbt::kVidDpiFileName, v, sizeof(v)) ? nbt::vidDpiParse(v) : 0;
}
int dpiDefault() {                                       // what nbt-aad uses without the page (it writes it), else 140
    char v[16];
    const int d = nbt::flagText(nbt::kVidDpiDefaultFileName, v, sizeof(v)) ? atoi(v) : 0;
    return d > 0 ? d : nbt::vidDpiDefault(1280, false);
}
void showDpi(bmw::PluginApp* app) {
    const bool pl = nbt::readIdriveLanguage() == nbt::kDisplayPl;
    char env[16], l[112];
    const int saved = dpiSaved(), def = dpiDefault();

    if (envFileText("NBT_VID_DPI", env, sizeof(env)) && env[0])
        snprintf(l, sizeof(l), pl ? "DPI %s - priorytet ma NBT_VID_DPI w nbt-aad.env"
                                  : "DPI %s - set by NBT_VID_DPI in nbt-aad.env (wins over this page)", env);
    else if (saved > 0 && saved != def)
        snprintf(l, sizeof(l), pl ? "DPI %d (domyślnie %d)" : "DPI %d (default %d)", saved, def);
    else
        snprintf(l, sizeof(l), pl ? "DPI %d (domyślne)" : "DPI %d (default)", saved > 0 ? saved : def);
    app->updateModel(kDpiValueModel, bmw::BasicString<char>(l));
}
bool saveDpi(int v, const char* how) {
    const nbt::FilePath file = nbt::dataFile(nbt::kVidDpiFileName);
    nbt::makeDataDir();
    FILE* f = fopen(file.c_str(), "w");
    if (!f) { alog("dpi: cannot write %s (errno %d)", file.c_str(), errno); return false; }
    fprintf(f, "%d\n", v);
    fclose(f);
    alog("dpi: %s -> %d (applies when Settings is left: nbt-aad restarts; NBT_VID_DPI in nbt-aad.env wins)", how, v);
    return true;
}
template <int Step>
bool onDpiStep(void*, const bmw::Parcel&) {
    char how[16];
    snprintf(how, sizeof(how), "%+d", Step);
    saveDpi(nbt::vidDpiStep(dpiSaved(), dpiDefault(), Step), how);
    if (g_app) showDpi(g_app);
    return true;
}

// ---- "Type a value": iDrive's speller ----
std::string g_dpiTyped;
// Every byte of an action's Parcel, for the log (hex), then the read position back at 0. Returns the byte count.
size_t parcelBytes(const bmw::Parcel& p, unsigned char* out, size_t cap, char* hex, size_t hexCap) {
    bmw::Parcel& w = const_cast<bmw::Parcel&>(p);
    w.setDataPos(0);
    size_t n = 0;
    unsigned char c;
    while (n < cap && p.readUInt8(c)) out[n++] = c;
    w.setDataPos(0);
    size_t h = 0;
    hex[0] = 0;
    for (size_t i = 0; i < n && h + 4 < hexCap; ++i) h += snprintf(hex + h, hexCap - h, "%02x ", out[i]);
    return n;
}
void showDpiTyped(bmw::PluginApp* app, const char* text) {
    app->updateModel(kDpiTypedModel, bmw::BasicString<char>(text));
}
bool onDpiKey(void*, const bmw::Parcel& p) {
    unsigned char b[128];
    char hex[400];
    const size_t n = parcelBytes(p, b, sizeof(b), hex, sizeof(hex));
    const std::string key = nbt::spellerText(b, n);
    const nbt::SpellerEdit e = nbt::spellerApply(g_dpiTyped, key, 3);
    static const char* const kEdit[] = { "ignored", "appended", "deleted", "cleared", "full" };
    alog("speller: key %u bytes [%s] -> '%s' %s -> '%s'", (unsigned)n, hex, key.c_str(), kEdit[e], g_dpiTyped.c_str());
    if (g_app) showDpiTyped(g_app, g_dpiTyped.c_str());
    return true;
}
bool onDpiTypedOk(void*, const bmw::Parcel& p) {
    unsigned char b[128];
    char hex[400];
    const size_t n = parcelBytes(p, b, sizeof(b), hex, sizeof(hex));
    // OK carries the speller's whole text (car: [id][length][UTF-16BE]): that is the value; else the presses.
    const std::string okText = nbt::spellerText(b, n);
    const std::string typed = nbt::spellerOkValue(okText, g_dpiTyped, 3);
    const int v = nbt::vidDpiParse(typed.c_str());
    alog("speller: OK %u bytes [%s], text '%s', keys '%s' -> '%s' -> %d", (unsigned)n, hex, okText.c_str(),
         g_dpiTyped.c_str(), typed.c_str(), v);
    if (v <= 0) {
        if (g_app) showDpiTyped(g_app, "80 - 320");
        g_dpiTyped.clear();
        return true;
    }
    saveDpi(v, "typed");
    g_dpiTyped.clear();
    if (g_app) { showDpi(g_app); g_app->triggerEvent(kEvDpiPage); }
    return true;
}
bool onDpiInputFocus(void*, const bmw::Parcel& p) {
    bool focused = false;
    p.readBool(focused);
    alog("speller page focus -> %d", (int)focused);
    if (focused) { g_dpiTyped.clear(); if (g_app) showDpiTyped(g_app, ""); }
    return true;
}
bool onDpiReset(void*, const bmw::Parcel&) {
    const nbt::FilePath file = nbt::dataFile(nbt::kVidDpiFileName);
    if (fileExists(file.c_str()) && unlink(file.c_str()) != 0) alog("dpi: cannot remove %s (errno %d)", file.c_str(), errno);
    else alog("dpi: back to nbt-aad's default (%d)", dpiDefault());
    if (g_app) showDpi(g_app);
    return true;
}
bool onDpiFocus(void*, const bmw::Parcel& p) {
    bool focused = false;
    p.readBool(focused);
    if (focused && g_app) showDpi(g_app);
    return true;
}

// ---- Controller buttons page (#474) ----
int g_keysListening = -1;   // function whose press-a-button page is up and asking nbt-aad (-1 none)
int g_keysSaved = -1;       // function whose page shows "Saved" when it comes back
int g_keysFocused = -1;     // function whose page has the focus (-1 none)
int g_keysEnvSlot = -1;     // last press hit a button that nbt-aad.env sets: the page says so once
std::string keysFileText() {
    char t[256];
    return nbt::flagText(nbt::keys::kKeyFileName, t, sizeof(t)) ? std::string(t) : std::string();
}
// What each button sends, as nbt-aad sees it: NBT_KEY_<SLOT> in nbt-aad.env > the page's file > the default.
void keysEffective(uint32_t eff[nbt::keys::kSlots]) {
    nbt::keys::Map file, env;
    nbt::keys::parse(keysFileText().c_str(), file);
    for (int s = 0; s < nbt::keys::kSlots; ++s) {
        char name[32], v[24];
        snprintf(name, sizeof(name), "NBT_KEY_%s", nbt::keys::slotName(s));
        if (envFileText(name, v, sizeof(v)) && v[0]) { env.set[s] = true; env.key[s] = (uint32_t)strtoul(v, NULL, 0); }
    }
    nbt::keys::effective(file, env, eff);
}
void showKeysLayouts(bmw::PluginApp* app) {
    uint32_t eff[nbt::keys::kSlots];
    keysEffective(eff);
    const int p = nbt::keys::presetOf(eff);
    app->updateModel(kKeysStdModel, p == nbt::keys::kStandard);
    app->updateModel(kKeysId4Model, p == nbt::keys::kId4);
}
void showKeysText(bmw::PluginApp* app, unsigned textId) {
    bmw::Map<unsigned, bmw::Variant> cells;
    bmw::DataTableBase table(&cells, 1);
    unsigned key = 0;
    bmw::Variant& v = cells[key];
    delete v.m_obj;
    v.m_obj = new bmw::Variant::ObjectContainer<bmw::TextID>(bmw::TextID(textId));
    app->updateModel(kKeysTextModel, table);
}
void showKeysNow(bmw::PluginApp* app, int fn) {
    uint32_t eff[nbt::keys::kSlots];
    keysEffective(eff);
    std::string l = nbt::keys::buttonsFor(nbt::keys::functionKey(fn), eff);
    if (g_keysEnvSlot >= 0) {
        char b[96];
        snprintf(b, sizeof(b), nbt::readIdriveLanguage() == nbt::kDisplayPl
                 ? " - %s: NBT_KEY_%s w nbt-aad.env" : " - %s: NBT_KEY_%s in nbt-aad.env", nbt::keys::buttonLabel(g_keysEnvSlot),
                 nbt::keys::slotName(g_keysEnvSlot));
        l += b;
        g_keysEnvSlot = -1;
    }
    app->updateModel(kKeysNowModel, bmw::BasicString<char>(l.c_str()));
}
void keysAsk(int fn) {                                   // (re)write the request: nbt-aad drops it after 3 s
    FILE* f = fopen(nbt::keys::kLearnPath, "w");
    if (!f) return;
    fprintf(f, "%u\n", (unsigned)nbt::keys::functionKey(fn));
    fclose(f);
}
template <int Fn>
bool onKeysFnFocus(void*, const bmw::Parcel& p) {
    bool focused = false;
    p.readBool(focused);
    if (!focused) {
        // Not cancelled here: the press that leaves this page (iDrive opens that button's screen) must still find the
        // request; it goes stale by itself once the app stops rewriting it.
        if (g_keysListening == Fn) g_keysListening = -1;
        if (g_keysFocused == Fn) g_keysFocused = -1;
        return true;
    }
    g_keysFocused = Fn;
    if (!g_app) return true;
    if (g_keysSaved == Fn) {
        g_keysSaved = -1;
        g_keysListening = -1;
        showKeysText(g_app, kKeysSavedText);
    } else {
        showKeysText(g_app, kKeysPressText);
        g_keysListening = Fn;
        keysAsk(Fn);
    }
    showKeysNow(g_app, Fn);
    alog("controller buttons: page %d (key %u) %s", Fn, (unsigned)nbt::keys::functionKey(Fn),
         g_keysListening == Fn ? "waiting for a button" : "shows Saved");
    return true;
}
bool onKeysFocus(void*, const bmw::Parcel& p) {
    bool focused = false;
    p.readBool(focused);
    if (!focused) return true;
    g_keysListening = -1;
    unlink(nbt::keys::kLearnPath);                       // back on the list: nothing is waiting for a button
    if (g_app) showKeysLayouts(g_app);
    return true;
}
template <int Layout>
bool onKeysPreset(void*, const bmw::Parcel&) {
    nbt::keys::Map m;
    nbt::keys::presetMap(Layout, m);
    const nbt::FilePath file = nbt::dataFile(nbt::keys::kKeyFileName);
    if (m.empty()) {
        if (fileExists(file.c_str()) && unlink(file.c_str()) != 0) alog("controller buttons: cannot remove %s (errno %d)", file.c_str(), errno);
    } else {
        nbt::makeDataDir();
        FILE* f = fopen(file.c_str(), "w");
        if (!f) { alog("controller buttons: cannot write %s (errno %d)", file.c_str(), errno); return true; }
        fputs(nbt::keys::format(m).c_str(), f);
        fclose(f);
    }
    alog("controller buttons: %s layout (applies when Settings is left: nbt-aad restarts; NBT_KEY_* in nbt-aad.env wins)",
         Layout == nbt::keys::kId4 ? "ID4" : "standard");
    if (g_app) showKeysLayouts(g_app);
    return true;
}
// Status tick: keep the request fresh while a press-a-button page is up, and act on nbt-aad's answer.
// The page's focus event normally shows the answer: iDrive opened the pressed button's screen, and the event brings the page
// back. With the key hook iDrive never saw the press, so the page may simply still be there, with no focus event to come:
// then the text changes here as well. The answer is kept for one more tick, in case iDrive leaves the page only now.
void keysTick(bmw::PluginApp* app) {
    static int s_shownHere = -1;                         // function whose answer the last tick put on the page itself
    if (s_shownHere >= 0) {
        if (g_keysFocused == s_shownHere) { g_keysSaved = -1; g_keysEnvSlot = -1; }   // still there: seen, not for the next visit
        s_shownHere = -1;
    }
    if (g_keysListening >= 0) keysAsk(g_keysListening);
    FILE* f = fopen(nbt::keys::kLearnDonePath, "r");
    if (!f) return;
    char t[64] = "";
    size_t k = fread(t, 1, sizeof(t) - 1, f);
    t[k] = 0;
    fclose(f);
    unlink(nbt::keys::kLearnDonePath);
    nbt::keys::Done d;
    if (!nbt::keys::parseDone(t, d)) { alog("controller buttons: odd answer '%s'", t); return; }
    const int fn = nbt::keys::functionOf(d.key);
    if (d.what == nbt::keys::kLearnCancel) {
        g_keysListening = -1;
        alog("controller buttons: %s pressed, nothing changed", nbt::keys::buttonLabel(d.slot));
        return;
    }
    if (d.what == nbt::keys::kLearnAssign) g_keysSaved = fn;
    else g_keysEnvSlot = d.slot;
    g_keysListening = -1;
    alog("controller buttons: %s -> key %u (%s), bringing the page back", nbt::keys::buttonLabel(d.slot), (unsigned)d.key,
         d.what == nbt::keys::kLearnAssign ? "saved by nbt-aad" : "NBT_KEY_ in nbt-aad.env sets it");
    if (fn >= 0 && g_keysFocused == fn) {
        const int envSlot = g_keysEnvSlot;
        if (d.what == nbt::keys::kLearnAssign) showKeysText(app, kKeysSavedText);
        else { g_keysListening = fn; keysAsk(fn); }      // nothing changed: the page still asks for a button
        showKeysNow(app, fn);
        g_keysEnvSlot = envSlot;
        s_shownHere = fn;
        alog("controller buttons: page %d is still on screen: answer shown there", fn);
    }
    if (fn >= 0) app->triggerEvent(kEvKeysFn0 + (unsigned)fn);
}

// Copy the printable run that follows `mark` in a file (the daemon exports "NBT-AAD-VERSION=<build>").
bool scanFileFor(const char* path, const char* mark, char* out, size_t n) {
    if (!n) return false;
    out[0] = 0;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    const size_t ml = strlen(mark);
    char buf[8192];
    std::string keep;
    ssize_t r;
    bool found = false;
    while (!found && (r = read(fd, buf, sizeof(buf))) > 0) {
        keep.append(buf, (size_t)r);
        const size_t p = keep.find(mark);
        if (p != std::string::npos) {
            size_t i = p + ml, j = 0;
            while (i < keep.size() && j + 1 < n && keep[i] > 32 && keep[i] < 127) out[j++] = keep[i++];
            out[j] = 0;
            found = j > 0;
        }
        if (keep.size() > ml) keep.erase(0, keep.size() - ml);   // keep a marker-length tail for the next chunk
    }
    close(fd);
    return found;
}

void showVersions(bmw::PluginApp* app) {
    if (!app) return;
    const bool pl = nbt::readIdriveLanguage() == nbt::kDisplayPl;
    char ver[48];
    char l[64];
    if (scanFileFor(nbt::daemonPath(), "NBT-AAD-VERSION=", ver, sizeof(ver)) && ver[0]) {
        snprintf(l, sizeof(l), "Android Auto: %s", ver);
    } else {
        snprintf(l, sizeof(l), pl ? "Android Auto: niezainstalowane" : "Android Auto: not installed");
        alog("Version page: the daemon binary carries no NBT-AAD-VERSION tag");
    }
    app->updateModel(kDaemonVerModel, bmw::BasicString<char>(l));
    alog("Version page: %s", l);
    char av[64];
    snprintf(av, sizeof(av), "%s", NBT_AAD_APP_VERSION);
    for (size_t i = 0; av[i]; ++i)
        if (av[i] == ' ') { av[i] = 0; break; }          // one row, ~34 chars: drop " (date time)"
    snprintf(l, sizeof(l), pl ? "Aplikacja RHMI: %s" : "RHMI app: %s", av);
    app->updateModel(kAppVerModel, bmw::BasicString<char>(l));
    alog("Version page: %s", l);
}
bool onVersionFocus(void* /*app*/, const bmw::Parcel& /*p*/) { showVersions(g_runApp); return false; }

bool g_hudCyrillicShown = false;
void showHudCyrillic(bmw::PluginApp* app);

#include "key_hook_idrive.hpp"   // keep the phone's keys from iDrive

// ---- key hook (key_hook_idrive.hpp) ------------------------------------------------------------------------------
// nbt-aad acts on a hard key alone only while the hook really keeps it from iDrive, so it hears that every second while
// the hook is in, and at once on a change.
bool g_keyHookTold = false;
void tellKeyHook() {
    const uint32_t beat = keyhookimpl::heartbeatMs();
    const bool on = keyhookimpl::blocking() && beat;
    if (!on && !g_keyHookTold) return;
    g_keyHookTold = on;
    char cmd[32];                                        // with the heartbeat: nbt-aad stops trusting it when the hook does
    if (on) snprintf(cmd, sizeof(cmd), "keyhook %d %u", (int)(nbt::keyown::kKeepsCcs | nbt::keyown::kKeepsCcs35), (unsigned)beat);
    else snprintf(cmd, sizeof(cmd), "keyhook 0");
    sendToDaemon(cmd);
}

// OPTION while Android Auto is on screen: iDrive never got the press; our Settings page opens and Android Auto goes to the
// background. The press arrives on iDrive's MOST thread, which must not wait on iDrive's own UI, so it only wakes this
// thread. The library is kept loaded once the hook goes in (pinLibrary), so the thread can stay.
sem_t g_optionSem;
void onOptionKey() { sem_post(&g_optionSem); }           // iDrive's MOST thread

void* optionKeyThread(void*) {
    for (;;) {
        if (sem_wait(&g_optionSem) != 0) continue;       // EINTR
        bmw::PluginApp* app = g_runApp;
        if (!app) continue;
        // Off the hold first: leaving the blank state is wanted here, so nothing may put iDrive back on it, and Android
        // Auto going down must not send iDrive to its main menu (serviceHold).
        g_holding = false;
        g_hideSent = true;
        g_popupAside = false;
        app->triggerEvent(kEvSettings);                  // the page first, then the picture: no blank page in between
        sendToDaemon("hide option");
        alog("OPTION: event %u -> our Settings page, Android Auto to the background", kEvSettings);
    }
    return NULL;
}

void startOptionKeyThread() {
    static bool s_done = false;
    if (s_done) return;
    s_done = true;
    pthread_t th;
    if (sem_init(&g_optionSem, 0, 0) != 0 || pthread_create(&th, NULL, optionKeyThread, NULL) != 0) {
        alog("OPTION: no thread for the Settings page: the key only stays away from iDrive");
        return;
    }
    pthread_detach(th);
    keyhookimpl::g_onOptionKey = &onOptionKey;
    keyhookimpl::g_blankPage = &g_aaBlankPage;
}

// Once a second from the status poll: what nbt-aad asks for. Whose key a press is, the hook reads at the press itself
// (src/car/key_owner.hpp).
void keyHookTick(const DaemonState& d) {
    keyhookimpl::TickIn t;
    t.daemonAlive = d.pid > 0;
    t.modeField = d.keyHook;
    t.connected = !strcmp(d.state, "connected");
    keyhookimpl::tick(t);
    if (keyhookimpl::blocking()) startOptionKeyThread(); // only once the library is pinned
    tellKeyHook();
}


void statusRunBody(bmw::PluginApp* app);

// The poll runs on iDrive's shared plugin thread pool (see controlPortBusy); log any tick slower than 20 ms
// (nbt-aad-app.log stays readable over SSH even while iDrive is frozen).
void statusRun(void* /*self*/) {
    bmw::PluginApp* app = g_runApp;
    if (!app) return;                                   // finalized: stop polling
    const uint32_t t0 = nowMs();
    statusRunBody(app);
    const uint32_t dt = nowMs() - t0;
    if (dt > 20) alog("slow status tick: %u ms", dt);
}

void statusRunBody(bmw::PluginApp* app) {
    {
        // Bench aid (IDEmu cannot move the focus with the knob yet): NBT_APP_OPEN in nbt-aad.env opens a page:
        // dpi | dpi-input | <event id>. Read 20 s after the first status tick; when the key is present it is re-read
        // every 3 s and every new value opens again ("dpi#2" = dpi once more), so a bench run can walk the pages by
        // editing the file. Without the key the file is read once.
        static uint32_t s_first = 0, s_next = 0;
        static bool s_off = false;
        static char s_last[24] = "";
        if (!s_off) {
            if (!s_first) s_first = nowMs() | 1u;
            if ((uint32_t)(nowMs() - s_first) >= 20000u && (int32_t)(nowMs() - s_next) >= 0) {
                s_next = nowMs() + 3000u;
                char w[24] = "";
                if (!envFileText("NBT_APP_OPEN", w, sizeof(w))) {
                    s_off = true;
                } else if (w[0] && strcmp(w, s_last)) {
                    snprintf(s_last, sizeof(s_last), "%s", w);
                    char* hash = strchr(w, '#');
                    if (hash) *hash = 0;
                    const unsigned ev = !strcmp(w, "dpi-input") ? kEvDpiInput : !strcmp(w, "dpi") ? kEvDpiPage
                                      : !strcmp(w, "keys") ? kEvKeysPage : (unsigned)strtoul(w, NULL, 10);
                    alog("NBT_APP_OPEN=%s -> event %u", s_last, ev);
                    if (ev) { showDpi(app); app->triggerEvent(ev); }
                }
            }
        }
    }
    keysTick(app);
    if (!g_navApproachShown) showNavApproach(app);
    if (!g_kombiVideoShown) showKombiVideo(app);
    if (!g_kombiMediaShown) showKombiMedia(app);
    if (!g_kombiClockShown) showKombiClock(app);
    if (!g_kombiCardShown) { showKombiCard(app); showCardStyle(app); }
    if (!g_gestureMuteShown) showGestureMute(app);
    if (!g_navPromptOwnShown) showNavPromptOwn(app);
    if (!g_browserEntShown) showBrowserEnt(app);
    if (!g_ent48kShown) showEnt48k(app);
    if (!g_radioTileShown) showRadioTile(app);
    if (!g_noLogShown) showNoLog(app);
    if (!g_autostartShown) showAutostart(app);
    if (!g_usbLogShown) showUsbLog(app);
    if (!g_menuIdriveShown) showMenuIdrive(app);
    if (!g_driveModeShown) showDriveMode(app);
    if (!g_kombiNavShown) showKombiNav(app);
    if (!g_warningsShown) showWarnings(app);
    if (!g_usbAaShown) showUsbAa(app);
    if (!g_phoneGpsShown) showPhoneGps(app);
    if (!g_wfdOnlyShown) showWfdOnly(app);
    if (!g_nativeAudioShown) showNativeAudio(app);
    if (!g_lciMediaShown) showLciMedia(app);
    if (!g_cpCompatShown) showCpCompat(app);
    if (!g_speechBtShown) showSpeechBt(app);
    if (!g_hudCyrillicShown) showHudCyrillic(app);
    servicePfOps(app);
    serviceIreboot();
    if (!g_stopPid) recoverScreenIfUnclean();            // killed / crashed outside Force Stop
    serviceStop();
    serviceAutostart();
    serviceBootGuardSettle();
    DaemonState d = readDaemonState();
    bool connecting = !strcmp(d.state, "connecting"), connected = !strcmp(d.state, "connected");

    // "state|carplay|wfd|usb|transport", written by the daemon from measured facts. The chain is
    // carplay.ini -> wfd0 -> USB, so the row names the link that is missing and the setting that fixes it.
    char rec[72] = {0};
    { FILE* sf = fopen("/dev/shmem/nbt-aad-status", "r");
      if (sf) { if (fscanf(sf, "%71s", rec) != 1) rec[0] = 0; fclose(sf); } }
    char st[24] = {0}, tr[8] = {0};
    int hasIni = 0, hasWfd = 0, hasUsb = 0;
    sscanf(rec, "%23[^|]|%d|%d|%d|%7s", st, &hasIni, &hasWfd, &hasUsb, tr);
    // "net|hint" (status_hint.hpp; absent from an older daemon): the network offered and why a phone is stuck.
    char net[8] = {0}, hint[8] = {0};
    { FILE* hf = fopen("/dev/shmem/nbt-aad-hint", "r");
      if (hf) { char hrec[24] = {0}; if (fscanf(hf, "%23s", hrec) == 1) sscanf(hrec, "%7[^|]|%7s", net, hint); fclose(hf); } }
    unsigned statusText = kTextAaDefault;
    if (!strcmp(st, "connected"))       statusText = !strcmp(tr, "usb") ? kTextAaUsbOk : kTextAaWifiOk;
    else if (!strcmp(st, "connecting")) statusText = !strcmp(hint, "nojoin") ? kTextAaNoJoin : kTextAaConnecting2;
    else if (d.pid > 0) {
        // Which link the driver should use: the USB-only setting wins, then carplay.ini, then Wi-Fi Direct.
        // usbAaOn() is the same flag file the daemon reads, so both sides agree without a second channel.
        // A hint (stuck on Bluetooth / Wi-Fi / refused by the car) comes before the network name.
        static const unsigned kWaitText[] = { kTextAaWaitUsb, kTextAaCoding, kTextAaNoJoin, kTextAaNoBt,
                                              kTextAaWaitWfdNet, kTextAaWaitCarplay, kTextAaWaitWfd, kTextAaUsbOnly,
                                              kTextAaNoPhone, kTextAaNoWifi, kTextAaNoSsid, kTextAaBtAudio };
        statusText = kWaitText[nbt::waitingKind(usbAaOn(), net, hint, hasIni != 0, hasWfd != 0)];
    }
    unsigned want = statusText;                                          // the Media/Radio entry row
    if (want != g_shownText) {
        bmw::TextID text(want);
        app->updateModel(kEntryTextModel, text);
        alog("entry text -> %u (%s)", want, want == kTextConnecting ? "connecting" : "default");
        g_shownText = want;
    }
    // A try that already failed to join: say re-pair (no spinner) even while the phone keeps retrying.
    if (connecting && statusText == kTextAaNoJoin) connecting = false;
    if (!fileExists(nbt::appFile("spinner.disable").c_str())) setConnectingAnimation(app, connecting);
    unsigned row = connected ? kTextRowOpen : connecting ? kTextRowConnecting : kTextStart;   // our menu's Start row
    if (!connected && !connecting && statusText != kTextAaDefault) row = statusText;   // waiting or missing link: say why
    if (row != g_shownRow) {
        bmw::TextID text(row);
        app->updateModel(kStartRowModel, text);
        alog("start row text -> %u (%s)", row, d.state);
        g_shownRow = row;
    }
    if (!serviceAutostartHandoff(app, d, connected)) serviceHold(app, d);
    keyHookTick(d);                                      // after the hold: it reads whether Android Auto owns the screen
    if (connected && strcmp(g_prevState, "connected") != 0 && g_entryStart) {
        g_entryStart = false;                            // one shot, before the return-to-menu step below moves iDrive
        if (time(NULL) - g_startTime <= kHomeWindowS &&
            nbt::entrykey::showOnConnect(g_focusKnown, g_menuFocused, d.overlay != 0)) {
            sendShow();
            alog("connected after the Open Android Auto entry, our menu on top: asking nbt-aad to come to the front");
        }
    }
    if (connected && strcmp(g_prevState, "connected") != 0 && g_wantHome && holdEnabled()) {
        g_wantHome = false;                              // serviceHold() holds iDrive on state 13 instead of the main menu
    } else if (connected && strcmp(g_prevState, "connected") != 0 && g_wantHome) {
        g_wantHome = false;
        long since = (long)(time(NULL) - g_startTime);
        unsigned ev = menuReturnEvent();
        bool onTop = g_focusKnown ? g_menuFocused : since <= kHomeWindowS;
        if (!ev) alog("connected: return to menu off (NBT_MENU_RETURN=off)");
        else if (!onTop) alog("connected %ld s after Start, our menu not on top (focus %s): no navigation", since,
                              g_focusKnown ? "reported off" : "unknown");
        else {
            app->triggerEvent(ev);
            alog("connected %ld s after Start: event %u -> %s", since, ev, ev == kEvGoHome ? "iDrive main menu" : "Media/Radio list");
        }
    }
    strncpy(g_prevState, d.state, sizeof(g_prevState) - 1);
    app->post(reinterpret_cast<bmw::Runnable*>(&g_statusRunnable), kStatusPollMs);
}

void startStatusPolling(bmw::PluginApp* app) {
    const nbt::FilePath statusOff = nbt::appFile(kStatusOff);
    if (fileExists(statusOff.c_str())) {
        alog("status polling disabled by %s (no live texts, no return to menu, no stop timeouts)", statusOff.c_str());
        return;
    }
    void** base = reinterpret_cast<void**>(dlsym(RTLD_DEFAULT, "_ZTVN3bmw8RunnableE"));
    if (base) memcpy(g_statusVtbl, base, sizeof(g_statusVtbl));
    else { g_statusVtbl[0] = NULL; g_statusVtbl[1] = NULL; }
    g_statusVtbl[2] = reinterpret_cast<void*>(&runnableNoop);
    g_statusVtbl[3] = reinterpret_cast<void*>(&runnableNoop);
    g_statusVtbl[4] = reinterpret_cast<void*>(&statusRun);
    g_statusRunnable.vptr = g_statusVtbl + 2;
    keyhookimpl::start();
    g_runApp = app;
    app->post(reinterpret_cast<bmw::Runnable*>(&g_statusRunnable), 2000);
    alog("status polling posted (%s every %u ms)", kStateFile, kStatusPollMs);
}

// ---- the app object -----------------------------------------------------------------------------------------------
void* g_vtbl[2 + kVtblSlots];   // [offset-to-top, typeinfo, slots...] copied from bmw::PluginApp's vtable
void* g_baseOnInit = NULL;
bmw::PluginApp* g_app = NULL;

// "Open Android Auto" entry / favourite key (raAction 2): see rhmiapp/entry_key.hpp.
bool onEntryAction(void* self, const bmw::Parcel& /*args*/) {
    // Fire event 53 from the app that owns our menu (g_runApp: the one whose events 50-52 are car-proven); `self` is
    // this entry's own pluginApp, which may be a separate instance without event 53.
    bmw::PluginApp* app = g_runApp ? g_runApp : static_cast<bmw::PluginApp*>(self);
    DaemonState d = readDaemonState(true);               // driver action: may launch
    bool connected = d.pid != 0 && !strcmp(d.state, "connected");
    nbt::entrykey::Action a = nbt::entrykey::decide(d.pid != 0, connected, d.pid != 0 && d.overlay != 0, g_stopPid != 0);
    alog("entry button pressed (raAction %u): nbt-aad %s (pid %d, overlay %d%s)", kEntryAction, d.state, d.pid,
         d.overlay, g_stopPid ? ", stop/restart in progress" : "");
    switch (a) {
    case nbt::entrykey::kNothing:
        alog("entry: Android Auto is already on screen");
        return true;
    case nbt::entrykey::kShow:
        startDaemonOrShow();
        return true;
    case nbt::entrykey::kMenu:
        break;
    case nbt::entrykey::kStartAndMenu:
        bootGuardReset("Open Android Auto entry");
        startDaemonOrShow();                             // not running: launches nbt-aad
        g_entryStart = true;
        break;
    }
    if (app) {                                           // NbtAad_Direct.xml has no menu / event 53: iDrive ignores it
        app->triggerEvent(kEvOpenMenu);
        alog("entry: event %u -> our menu (%s)", kEvOpenMenu, a == nbt::entrykey::kStartAndMenu ? "starting" : d.state);
    }
    return true;
}

// Force Stop / Restart are refused while Android Auto is on screen: then the iDrive menu under the overlay only gets
// knob input meant for the phone. Exit to iDrive first (phone's car icon / BACK hold), then use the menu.
bool guardedByOverlay(const char* what) {
    DaemonState d = readDaemonState();
    if (d.pid > 0 && d.overlay) {
        alog("%s ignored: Android Auto is on screen (stray knob input); exit to iDrive first", what);
        return true;
    }
    return false;
}

bool onStartRow(void*, const bmw::Parcel&) {
    alog("menu: Start (raAction %u)", kActStart);
    if (g_stopPid) { alog("start ignored: a stop/restart is in progress"); return true; }
    bootGuardReset("menu Start");
    startDaemonOrShow();
    return true;
}

bool onStopRow(void*, const bmw::Parcel&) {
    alog("menu: Force Stop (raAction %u)", kActStop);
    if (g_stopPid || guardedByOverlay("force stop")) return true;
    beginStop(false);
    return true;
}

bool onRestartRow(void*, const bmw::Parcel&) {
    alog("menu: Restart (raAction %u)", kActRestart);
    if (g_stopPid || guardedByOverlay("restart")) return true;
    beginStop(true);
    return true;
}

// ---- restart after a Settings change (rhmiapp-68, settings_watch.hpp) ----------------------------------------------
// Snapshot of every checkbox when the Settings hub is entered; compared when iDrive comes back to the Android Auto
// main page. Anything different and nbt-aad running = Restart (the same path as the Restart row), so a change applies
// at once instead of "at the next Start / Restart". The snapshot stays pending if Settings is left another way (a hard
// key), and is compared the next time the main page shows. NBT_SETTINGS_RESTART=0 in nbt-aad.env turns it off.
// The five submenus (rhmiapp-107) belong to the same visit: opening one does not re-snapshot (settingsPageEntered()
// keeps the pending snapshot) and closing one does not compare, so a change made on any page under Settings still
// restarts nbt-aad exactly once, on the way out to the menu.
const char* const kSettingsFlags[] = {
    kAutostartFlag, nbt::usblog::kFlagName, kMenuIdriveFlag, kDriveModeFlag, kKombiNavFlag, kNoLogFlag,
    kSpeechBtFlag, kNoBtAutoSourceFlag, kWarnFlag, kUsbAaFlag, kPhoneGpsFlag, kWfdOnlyFlag, kNativeAudioFlag, kLciMediaFlag, kCpCompatFlag,
    nbt::kHudAsciiFlagName,   // the 6WA HUD reads it at start: leaving Settings restarts nbt-aad so the change applies
    kKombiMediaFlag, kGestureMuteFlag, kNavPromptMixFlag, kBrowserEntFlag, kEnt48kFlag, kRadioTileFlag,
    kKombiClockFlag, kKombiCardFlag, kKombiCardSquareFlag,   // Cluster panel / Media card style: restart too
    kKombiTempsFlag, kKombiTempsFFlag, kKombiCardFirstFlag,  // Cluster panel: temperatures, media card first
};
// Every Settings control restarts nbt-aad on the way out when it changed: the flag files above, plus the choices
// that are not plain flags (compared in settingsBackOnMainPage): car manufacturer, HUD profile, favourites bar,
// Show directions, cluster map profile, display density (DPI), controller buttons. tests/test_rhmi_actions.py checks that every
// checkbox flag is listed. "The way out" is iDrive back on our menu (state 10) or on Android Auto (state 13).
const size_t kSettingsFlagCount = sizeof(kSettingsFlags) / sizeof(kSettingsFlags[0]);
bool settingFlagSet(const char* name) { return nbt::flagSet(name); }
std::string g_setSnap;
bool g_setSnapPending = false;
time_t g_setSnapTime = 0;

int g_clusterAtEntry = -1;
bool g_favOffAtEntry = false;
int g_navApproachAtEntry = 0;
int g_dpiAtEntry = 0;
std::string g_keysAtEntry;
int g_mapAtEntry = -1;
int mapProfileNow() {
#ifdef NBT_CLUSTER_VIDEO
    return (int)aa_cluster::map_setting();
#else
    return -1;
#endif
}

void settingsPageEntered() {
    if (g_setSnapPending) return;                        // keep the snapshot of the first visit since the last check
    g_setSnap = nbt::settingsSnapshot(kSettingsFlags, kSettingsFlagCount, &settingFlagSet);
    g_vehicleAtEntry = readVehicleChoice();
    g_clusterAtEntry = clusterChoice();
    g_favOffAtEntry = fileExists(nbt::favouriteDisabledPath().c_str());
    g_navApproachAtEntry = navApproachChoice();
    g_dpiAtEntry = dpiSaved();
    g_keysAtEntry = keysFileText();
    g_mapAtEntry = mapProfileNow();
    g_setSnapPending = true;
    g_setSnapTime = time(NULL);
}

void settingsBackOnMainPage() {
    if (!g_setSnapPending) return;
    g_setSnapPending = false;
    const std::string now = nbt::settingsSnapshot(kSettingsFlags, kSettingsFlagCount, &settingFlagSet);
    std::string diff = nbt::settingsDiff(kSettingsFlags, kSettingsFlagCount, g_setSnap, now);
    const std::string vehicleNow = readVehicleChoice();
    if (!g_vehicleAtEntry.empty() && vehicleNow != g_vehicleAtEntry) {
        if (!diff.empty()) diff += ", ";
        diff += "car manufacturer " + g_vehicleAtEntry + " -> " + vehicleNow;
    }
    const int clusterNow = clusterChoice();
    if (clusterNow != g_clusterAtEntry) {
        if (!diff.empty()) diff += ", ";
        diff += std::string("HUD profile ") + (g_clusterAtEntry < 0 ? "unset" : kClusterValues[g_clusterAtEntry]) + " -> " +
                (clusterNow < 0 ? "unset" : kClusterValues[clusterNow]);
    }
    const bool favOffNow = fileExists(nbt::favouriteDisabledPath().c_str());
    if (favOffNow != g_favOffAtEntry) {
        if (!diff.empty()) diff += ", ";
        diff += favOffNow ? "favourites bar off" : "favourites bar on";
    }
    const int navApproachNow = navApproachChoice();
    if (navApproachNow != g_navApproachAtEntry) {
        if (!diff.empty()) diff += ", ";
        diff += std::string("show directions ") + kNavApproachValues[g_navApproachAtEntry] + " -> " +
                kNavApproachValues[navApproachNow];
    }
    const int mapNow = mapProfileNow();
    if (mapNow != g_mapAtEntry) {
        if (!diff.empty()) diff += ", ";
        char b[48];
        snprintf(b, sizeof(b), "cluster map profile %d -> %d", g_mapAtEntry, mapNow);
        diff += b;
    }
    const int dpiNow = dpiSaved();
    if (dpiNow != g_dpiAtEntry) {
        if (!diff.empty()) diff += ", ";
        char b[48];
        snprintf(b, sizeof(b), "DPI %d -> %d", g_dpiAtEntry, dpiNow);   // 0 = nbt-aad's default
        diff += b;
    }
    if (keysFileText() != g_keysAtEntry) {               // presses already applied; the layout rows need the restart
        if (!diff.empty()) diff += ", ";
        diff += "controller buttons";
    }
    DaemonState d = readDaemonState();
    nbt::SettingsRestart r = nbt::settingsRestartDecide(
        !diff.empty(), envFlagOn("NBT_SETTINGS_RESTART", true), d.pid != 0,
        g_lastLaunch != 0 && g_lastLaunch >= g_setSnapTime, g_stopPid != 0);
    switch (r) {
    case nbt::SR_NONE: return;
    case nbt::SR_OFF:
        alog("settings changed (%s): NBT_SETTINGS_RESTART=0, they apply at the next Start / Restart", diff.c_str());
        return;
    case nbt::SR_NOT_RUNNING:
        alog("settings changed (%s): nbt-aad is not running, the next Start reads them", diff.c_str());
        return;
    case nbt::SR_STARTED_SINCE:
        alog("settings changed (%s): nbt-aad was started after the change and already has them", diff.c_str());
        return;
    case nbt::SR_BUSY:
        alog("settings changed (%s): a stop/restart is already under way", diff.c_str());
        return;
    case nbt::SR_RESTART:
        alog("settings changed (%s) -> restarting nbt-aad (pid %d, %s)", diff.c_str(), d.pid, d.state);
        beginStop(true);
        return;
    }
}

bool onMenuFocus(void*, const bmw::Parcel& p) {
    bool f = false;
    p.readBool(f);
    g_focusKnown = true;
    g_menuFocused = f;
    if (f) { g_settingsFocused = false; g_colourFocused = false; }
    alog("menu state %u focus -> %d", kMenuState, (int)f);
    if (f) g_ow.onOwnState(nbt::OverlayWatch::kMenuState, nowMs());   // iDrive is on our menu (CDS: 50000)
    if (f) settingsBackOnMainPage();                     // back from Settings: restart if a checkbox changed
    // BACK and tilt-left also reach iDrive and pop it from the blank state 13 to its parent, our menu. Until the 1 s
    // status poll put it back, knob turns / pushes drove our menu rows under the Android Auto picture (car
    // 2026-10-28, nbt-aad-app-11: ten pops in 10 s). Put iDrive back on state 13 right here instead.
    if (f && g_app && holdEnabled() && g_holding && g_aaSeen && !callActive()) {
        DaemonState d = readDaemonState();
        if (d.pid > 0 && d.overlay == 1) {               // 2 = BACK held: the hold may be about to minimize
            struct timespec ts;
            clock_gettime(CLOCK_MONOTONIC, &ts);
            long long now = (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
            static long long s_last = 0;
            if (now - s_last >= 300) {
                s_last = now;
                fireHold(g_app, "BACK/tilt popped to our menu (immediate)");
            }
        }
    }
    return true;
}

// Settings hub (hmiState 14, rhmiapp-39, submenus rhmiapp-107): pure XML navigation (hmiAction 80 -> state 14), like the
// About page; its five rows are hmiActions 1555-1559. The hub itself holds no control, so this callback handles screen
// ownership and takes the settings snapshot for the restart decision, and still refreshes every model once (cheap, and
// it keeps the models right before the first submenu opens). Each submenu refreshes its own rows on its own focus.
// Favourites bar switch (rhmiapp-98): one checkbox on Settings > Screen & controls. It reads
// "Disable Favorites Bar" and is ticked exactly when the disabled marker exists - the file is the state, the tick
// only reflects it, the same rule every other row on this page follows.
void showFavouriteBar(bmw::PluginApp* app) {
    if (app) app->updateModel(250, fileExists(nbt::favouriteDisabledPath().c_str()));
}
bool onFavouriteBarToggle(void*,const bmw::Parcel&) {
    if(fileExists(nbt::favouriteDisabledPath().c_str()))unlink(nbt::favouriteDisabledPath().c_str());   // unticked: bar back on
    else {
        nbt::makeDataDir();int fd=open(nbt::favouriteDisabledPath().c_str(),O_WRONLY|O_CREAT|O_TRUNC,0666);
        if(fd>=0)close(fd);else alog("favourites bar: cannot save switch errno=%d",errno);
    }
    alog("favourites bar %s", fileExists(nbt::favouriteDisabledPath().c_str()) ? "disabled" : "enabled");
    if(g_app)showFavouriteBar(g_app);
    return true;
}
// "Extended character set in HUD" (6WA street names and song title in Hangul, CJK, Cyrillic, Greek, ...): ticked by
// default. Unticking writes <data dir>/hud-ascii, which hud6wa_display.cpp reads (ASCII only); NBT_HUD_UNICODE in
// nbt-aad.env still wins. The old opt-in file hud-cyrillic is not read any more, so it changes nothing.
void showHudCyrillic(bmw::PluginApp* app) {
    app->updateModel(251, !nbt::flagSet(nbt::kHudAsciiFlagName));
    g_hudCyrillicShown = true;
}
bool onHudCyrillicToggle(void*,const bmw::Parcel&) {
    const char* n = nbt::kHudAsciiFlagName;
    if (nbt::flagSet(n)) {                                        // ticked again: the extended set is back
        unlink(nbt::dataFile(n).c_str());
        unlink(nbt::appFile(n).c_str());
    } else {                                                      // unticked: ASCII only
        nbt::makeDataDir();
        int fd=open(nbt::dataFile(n).c_str(),O_WRONLY|O_CREAT|O_TRUNC,0666);
        if(fd>=0)close(fd);else alog("hud characters: cannot save switch errno=%d",errno);
    }
    alog("HUD extended character set %s", nbt::flagSet(n) ? "off (ASCII only)" : "on");
    if(g_app)showHudCyrillic(g_app);
    return true;
}
// ---- Settings submenus (rhmiapp-107) -------------------------------------------------------------------------------
// Settings (state 14) is a hub of five rows; each row opens a child page of 14. The controls keep the ids, models and
// actions they had on the flat page, so the saved flags, the handlers and the restart-on-exit snapshot (kSettingsFlags,
// settingsBackOnMainPage) are unchanged: the snapshot is taken when the hub is entered and compared when iDrive is back
// on the menu, not when a submenu is opened, so a change made anywhere under Settings still restarts nbt-aad once.
// A page refreshes its own rows from their flag files when it takes the focus, the way the hub used to refresh all of
// them, so a box shows the saved value the moment iDrive opens its page.
void refreshSettingsPage(unsigned state, bmw::PluginApp* app) {
    if (!app) return;
    switch (state) {
    case kSettingsConnState:      // Connection
        showAutostart(app);
        showUsbAa(app);
        showWfdOnly(app);
        showPhoneGps(app);
        showCpCompat(app);
        break;
    case kSettingsAudioState:     // Audio
        showNativeAudio(app);
        showLciMedia(app);
        showNavPromptOwn(app);
        showSpeechBt(app);
        showBrowserEnt(app);
        showEnt48k(app);
        showBtAutoSource(app);
        showRadioTile(app);
        break;
    case kVolumeStyleState:
        showVolumeStyle(app);
        break;
    case kSettingsScreenState:    // Screen & controls
        showMenuIdrive(app);
        showGestureMute(app);
        showFavouriteBar(app);
        showDriveMode(app);
        showWarnings(app);
        showDpi(app);
        break;
    case kSettingsClusterState:   // Cluster & HUD
        showKombiNav(app);
        showNavApproach(app);
        showHudCyrillic(app);
        break;
    case kSettingsDiagState:      // Diagnostics
        showUsbLog(app);
        showNoLog(app);
        break;
    default:
        break;
    }
}

// Focus notification of one Settings submenu (addFocusHandler(state, &onSettingsSubFocus<kXxxState>)). The Parcel only
// says gained / lost, the page itself is in the template argument.
template <unsigned State>
bool onSettingsSubFocus(void*, const bmw::Parcel& p) {
    bool f = false;
    p.readBool(f);
    // iDrive is in our menu here: inOurMenu() must keep holding (rhmiapp-32/37). The overlay watch is not told, as on
    // the deeper Settings pages (19/20/21/54): opening a page is driver input, so its context is not a car overlay.
    g_settingsFocused = f;
    if (!f) return true;
    g_colourFocused = false;
    refreshSettingsPage(State, g_app);
    return true;
}

bool onSettingsFocus(void*, const bmw::Parcel& p) {
    bool f = false;
    p.readBool(f);
    g_focusKnown = true;
    g_settingsFocused = f;
    alog("settings state %u focus -> %d", kSettingsState, (int)f);
    if (!f) return true;
    g_colourFocused=false;
    const bool f15 = clusterChoice() == kF15Choice;
    if (f15 && readDaemonState().overlay) {
        // Settings is native iDrive UI. Release the picture and exclusive focus while the phone stays connected.
        g_holding = false;
        g_hideSent = true;
        sendToDaemon("hide settings");
        alog("settings: moved Android Auto to the background");
    }
    g_ow.onOwnState(nbt::OverlayWatch::kSettingsState, nowMs());   // iDrive is in our menu, not on a car screen
    settingsPageEntered();                               // checkbox snapshot for the restart on leaving
    if (g_app && !f15) {
        showAutostart(g_app);
        showUsbLog(g_app);
        showMenuIdrive(g_app);
        showDriveMode(g_app);
        showKombiNav(g_app);
        showKombiVideo(g_app);
        showNavApproach(g_app);
        showNoLog(g_app);
        showHudCyrillic(g_app);
        showClusterType(g_app);
        showWarnings(g_app);
        showUsbAa(g_app);
        showPhoneGps(g_app);
        showWfdOnly(g_app);
        showNativeAudio(g_app);
        showLciMedia(g_app);
        showCpCompat(g_app);
        showSpeechBt(g_app);
        alog("settings: all checkbox models refreshed (hub)");
    }
    if (g_app) showFavouriteBar(g_app);  // Refresh the externally editable Favorites marker on re-entry.
    return true;
}

// About page text: one-cell Richtext list (see kAboutModel).
void showAbout(bmw::PluginApp* app) {
    bmw::Map<unsigned, bmw::Variant> cells;
    bmw::DataTableBase table(&cells, 1);
    unsigned key = 0;
    bmw::Variant& v = cells[key];
    delete v.m_obj;                                      // fresh cell: NULL; ~Map frees whatever is left
    v.m_obj = new bmw::Variant::ObjectContainer<bmw::TextID>(bmw::TextID(kAboutText));
    app->updateModel(kAboutModel, table);
    alog("About: Richtext list model %u <- TextID %u", kAboutModel, kAboutText);
}

void addAction(bmw::PluginApp* self, unsigned id, bool (*stub)(void*, const bmw::Parcel&)) {
    bmw::ActionDelegate d;
    d.object = self;
    d.stub = stub;
    self->addHandler(id, d);
}

// Focus handler of one hmiState (same shape as the blocks in appOnInit, for the pages that need nothing else).
void addFocusHandler(bmw::PluginApp* self, unsigned state, bool (*stub)(void*, const bmw::Parcel&)) {
    bmw::ActionDelegate d;
    d.object = self;
    d.stub = stub;
    self->addHandler(state, kHandlerFocus, d);
}

bool appOnInit(bmw::PluginApp* self) {
    addAction(self, kEntryAction, &onEntryAction);
    addAction(self, kActStart, &onStartRow);
    addAction(self, kActStop, &onStopRow);
    addAction(self, kActRestart, &onRestartRow);
    addAction(self, kActAutostart, &onAutostartToggle);
    addAction(self, kActUsbLog, &onUsbLogToggle);
    addAction(self, kActMenuIdrive, &onMenuIdriveToggle);
    addAction(self, kActDriveMode, &onDriveModeToggle);
    addAction(self, kActKombiNav, &onKombiNavToggle);
    addAction(self, 411, &onClusterJ29);
    addAction(self, 412, &onCluster6wa);
    addAction(self, 413, &onCluster6wb);
    addAction(self, 415, &onCluster6waF15);
    addAction(self, 432, &onVolumeStylePick<nbt::kVolumeBmwMode>);
    addAction(self, 434, &onVolumeStylePick<nbt::kVolumeClassicMode>);
    addAction(self, 482, &onCluster6waF30);
    addAction(self, 1745, &onClusterG30);
    addAction(self, 421, &onVehiclePick<0>); addAction(self, 422, &onVehiclePick<1>);
    addAction(self, 423, &onVehiclePick<2>); addAction(self, 424, &onVehiclePick<3>);
    addAction(self, 425, &onVehiclePick<4>);
    {
        bmw::ActionDelegate veh; veh.object = self; veh.stub = &onVehicleFocus;
        self->addHandler(kVehicleState, kHandlerFocus, veh);
    }
    addAction(self, kActWarnings, &onWarningsToggle);
    addAction(self, kActUsbAa, &onUsbAaToggle);
    addAction(self, kActPhoneGps, &onPhoneGpsToggle);
    addAction(self, kActWfdOnly, &onWfdOnlyToggle);
    addAction(self, kActNativeAudio, &onNativeAudioToggle);
    addAction(self, kActLciMedia, &onLciMediaToggle);
    addAction(self, kActCpCompat, &onCpCompatToggle);
    addAction(self, 1614, &onNavApproachPick<0>);
    addAction(self, 1615, &onNavApproachPick<1>);
    addAction(self, 1616, &onNavApproachPick<2>);
    addAction(self, 1617, &onNavApproachPick<3>);
    addAction(self, 1635, &onDpiStep<10>);
    addAction(self, 1636, &onDpiStep<-10>);
    addAction(self, 1637, &onDpiStep<1>);
    addAction(self, 1638, &onDpiStep<-1>);
    addAction(self, 1639, &onDpiReset);
    addAction(self, 1661, &onDpiStep<5>);
    addAction(self, 1662, &onDpiStep<-5>);
    addAction(self, 1651, &onDpiKey);
    addAction(self, 1652, &onDpiTypedOk);
    addAction(self, 1673, &onKeysPreset<0>);
    addAction(self, 1674, &onKeysPreset<1>);
    addAction(self, kActKombiMedia, &onKombiMediaToggle);
    addAction(self, kActKombiClock, &onKombiClockToggle);
    addAction(self, kActKombiCard, &onKombiCardToggle);
    addAction(self, kActKombiTemps, &onKombiTempsToggle);
    addAction(self, kActKombiTempsF, &onKombiTempsFToggle);
    addAction(self, kActKombiCardFirst, &onKombiCardFirstToggle);
    addAction(self, 1547, &onCardStylePick<false>);
    addAction(self, 1548, &onCardStylePick<true>);
    addAction(self, kActGestureMute, &onGestureMuteToggle);
    addAction(self, kActNavPromptOwn, &onNavPromptOwnToggle);
    addAction(self, kActBrowserEnt, &onBrowserEntToggle);
    addAction(self, kActEnt48k, &onEnt48kToggle);
    addAction(self, kActRadioTile, &onRadioTileToggle);
    addAction(self, kActNoLog, &onNoLogToggle);
    using namespace aa_cluster;
    addAction(self, 1494, &onMapProfilePick<MapOff>);
    addAction(self, 1495, &onMapProfilePick<MapAutomatic>);
    addAction(self, 1496, &onMapProfilePick<MapJ29>);
    addAction(self, 1497, &onMapProfilePick<MapG30>);
    addAction(self, 1522, &onMapProfilePick<MapSixwbNbt>);
    addAction(self, 1518, &onMapProfilePick<MapSixwb>);
    addAction(self, 1514, &onMapProfilePick<MapRollsHud>);
    addAction(self, kActSpeechBt, &onSpeechBtToggle);
    addAction(self, kActBtAutoSource, &onBtAutoSourceToggle);
    addAction(self, kActPfInstall, &onPfInstallRow);
    addAction(self, kActPfCheck, &onPfCheckRow);
    addAction(self, kActIreboot, &onIrebootRow);
    addAction(self, kActPfUninstall, &onPfUninstallRow);
    addAction(self,248,&onFavouriteBarToggle);
    addAction(self,426,&onHudCyrillicToggle);
    g_initTime = time(NULL);
    {
        bmw::ActionDelegate d;
        d.object = self;
        d.stub = &onMenuFocus;
        self->addHandler(kMenuState, 1, d);
        bmw::ActionDelegate s;                           // Settings hub: snapshot for the restart, hold accounting
        s.object = self;
        s.stub = &onSettingsFocus;
        self->addHandler(kSettingsState, kHandlerFocus, s);
        // Settings submenus (rhmiapp-107): each page refreshes its own rows when iDrive shows it.
        addFocusHandler(self, kSettingsConnState, &onSettingsSubFocus<kSettingsConnState>);
        addFocusHandler(self, kSettingsAudioState, &onSettingsSubFocus<kSettingsAudioState>);
        addFocusHandler(self, kVolumeStyleState, &onSettingsSubFocus<kVolumeStyleState>);
        addFocusHandler(self, kSettingsScreenState, &onSettingsSubFocus<kSettingsScreenState>);
        addFocusHandler(self, kSettingsClusterState, &onSettingsSubFocus<kSettingsClusterState>);
        addFocusHandler(self, kSettingsDiagState, &onSettingsSubFocus<kSettingsDiagState>);
        bmw::ActionDelegate cluster;
        cluster.object = self;
        cluster.stub = &onClusterFocus;
        self->addHandler(kClusterState, kHandlerFocus, cluster);
        bmw::ActionDelegate map;
        map.object = self;
        map.stub = &onMapProfileFocus;
        self->addHandler(kMapProfileState, kHandlerFocus, map);
        bmw::ActionDelegate panel;
        panel.object = self;
        panel.stub = &onClusterPanelFocus;
        self->addHandler(kClusterPanelState, kHandlerFocus, panel);
        bmw::ActionDelegate cardStyle;
        cardStyle.object = self;
        cardStyle.stub = &onCardStyleFocus;
        self->addHandler(kMediaCardStyleState, kHandlerFocus, cardStyle);
        bmw::ActionDelegate navApproach;
        navApproach.object = self;
        navApproach.stub = &onNavApproachFocus;
        self->addHandler(kNavApproachState, kHandlerFocus, navApproach);
        bmw::ActionDelegate dpiPage;
        dpiPage.object = self;
        dpiPage.stub = &onDpiFocus;
        self->addHandler(kDpiState, kHandlerFocus, dpiPage);
        bmw::ActionDelegate dpiInput;
        dpiInput.object = self;
        dpiInput.stub = &onDpiInputFocus;
        self->addHandler(kDpiInputState, kHandlerFocus, dpiInput);
        addFocusHandler(self, kKeysState, &onKeysFocus);
        addFocusHandler(self, kKeysFnState0 + 0, &onKeysFnFocus<0>);
        addFocusHandler(self, kKeysFnState0 + 1, &onKeysFnFocus<1>);
        addFocusHandler(self, kKeysFnState0 + 2, &onKeysFnFocus<2>);
        addFocusHandler(self, kKeysFnState0 + 3, &onKeysFnFocus<3>);
        addFocusHandler(self, kKeysFnState0 + 4, &onKeysFnFocus<4>);
        addFocusHandler(self, kKeysFnState0 + 5, &onKeysFnFocus<5>);
        addFocusHandler(self, kKeysFnState0 + 6, &onKeysFnFocus<6>);
        addFocusHandler(self, kKeysFnState0 + 7, &onKeysFnFocus<7>);
        bmw::ActionDelegate vp;                          // Version page: fill the two labels when shown
        vp.object = self;
        vp.stub = &onVersionFocus;
        self->addHandler(kVersionState, kHandlerFocus, vp);
        bmw::ActionDelegate f;
        f.object = self;
        f.stub = &onAaFocus;
        self->addHandler(kAaState, kHandlerFocus, f);
        bmw::ActionDelegate v;
        v.object = self;
        v.stub = &onAaVisible;
        self->addHandler(kAaState, kHandlerVisible, v);
    }
    bool ok = self->onInit();
    showAbout(self);
    alog("onInit: raActions %u/%u/%u/%u/%u/%u/%u + menu focus handler + settings focus handler registered, base onInit -> %d, start with the car %s, "
         "save logs to USB %s, MENU opens iDrive %s", kEntryAction, kActStart, kActStop, kActRestart, kActAutostart,
         kActUsbLog, kActMenuIdrive, (int)ok, autostartOn() ? "on" : "off", nbt::usblog::enabled() ? "on" : "off",
         menuIdriveOn() ? "on" : "off");
    subscribeGear(self);                                 // gear (unless gear.disable) + call status (Fork F hold)
    startStatusPolling(self);
    return ok;
}

void appOnError(bmw::PluginApp* /*self*/, unsigned code, const bmw::BasicString<char>& text) {
    const char* s = text.raw();
    alog("onError %u: %s", code, s ? s : "(null)");
}

void appOnFinalize(bmw::PluginApp* self) {
    alog("onFinalize");
    g_runApp = NULL;                                     // no new status tick; one already running finds the hook shut down
    keyhookimpl::shutdown();
    tellKeyHook();
    self->onFinalize();
}

bmw::PluginApp* createApp(bmw::IDispatcher& dispatcher, const char* name, const bmw::Bundle& params, const bmw::Bundle& config) {
    alog("create(name=%s) %s", name ? name : "(null)", NBT_AAD_APP_VERSION);
    const nbt::FilePath disable = nbt::appFile(kDisable);
    if (fileExists(disable.c_str())) { alog("disabled by %s", disable.c_str()); return NULL; }
    if (g_app) { alog("create: already created"); return NULL; }

    void* mem = ::operator new(bmw::kPluginAppStorage);
    memset(mem, 0, bmw::kPluginAppStorage);
    bmw::PluginApp* app = new (mem) bmw::PluginApp(dispatcher, bmw::BasicString<char>(name ? name : "NbtAad"), 1, 0,
                                                   bmw::RHMI_INTERFACE_VERSION_1, params, config);

    // Own vtable: identical to bmw::PluginApp's, with our onInit/onError/onFinalize.
    void** base = *reinterpret_cast<void***>(app);
    memcpy(g_vtbl, base - 2, sizeof(g_vtbl));
    g_baseOnInit = g_vtbl[2 + kSlotOnInit];
    g_vtbl[2 + kSlotOnInit]     = reinterpret_cast<void*>(&appOnInit);
    g_vtbl[2 + kSlotOnError]    = reinterpret_cast<void*>(&appOnError);
    g_vtbl[2 + kSlotOnFinalize] = reinterpret_cast<void*>(&appOnFinalize);
    *reinterpret_cast<void***>(app) = g_vtbl + 2;

    g_app = app;
    alog("create: app %p (PluginApp vtable %p)", (void*)app, (void*)base);
    return app;
}

void destroyApp(void* app) {
    alog("destroy(%p)", app);
    if (!app) return;
    void** vt = *reinterpret_cast<void***>(app);
    reinterpret_cast<void (*)(void*)>(vt[1])(app);   // deleting destructor (PluginApp::~PluginApp + operator delete)
    if (app == g_app) g_app = NULL;
}

__attribute__((constructor)) void libraryLoaded() {
    // Hand install or NBTApps package (src/nbt_paths.hpp), decided here and only here. The loader runs this inside
    // dlopen, before the HMI can look up pluginAppInfo and call create(), and before any thread of ours exists (the
    // ones started later see the value through pthread_create). alog() just below already reads the logging flags.
    nbt::initPathsForApp();
    alog("library loaded into pid %d, %s", (int)getpid(), NBT_AAD_APP_VERSION);
    char v[96];
    nbt::huVersion(v, sizeof(v));
    alog("HU software / nav version: %s", v);
    alog("files: %s (daemon %s, settings %s, nbt-aad.env %s)", nbt::installName(), nbt::daemonPath(), nbt::dataDir(),
         nbt::confDir());
}

} // namespace

// ---- entry point looked up by ManagedPluginApp::init (dlsym "pluginAppInfo") -----------------------------------
extern "C" {
struct NbtPluginAppInfo {
    uint16_t versionMajor;
    uint16_t versionMinor;
    const char* name;
    const char* vendor;
    uint32_t rhmiInterfaceVersion;
    bmw::PluginApp* (*create)(bmw::IDispatcher&, const char*, const bmw::Bundle&, const bmw::Bundle&);
    void (*destroy)(void*);
};
__attribute__((visibility("default"))) NbtPluginAppInfo pluginAppInfo = {
    1, 0, "Android Auto", "NBT-AAD", 1, &createApp, &destroyApp
};
}
