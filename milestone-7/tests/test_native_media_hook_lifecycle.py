# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""Execute the real QNX hook with native ABI, file, clock and timer fixtures.

Only platform boundaries are replaced. start/stop, reader, onTimer, publishHook,
setTexts and native-string ownership are the production implementations.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
source = (ROOT / "rhmiapp/native_media_hook.hpp").read_text()


def boundary(signature, body):
    global source
    start = source.index(signature)
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    source = source[:opening + 1] + "\n" + body + "\n" + source[end - 1:]


source = source.replace('#include "../src/audio/native_media_record.hpp"', '#include "audio/native_media_record.hpp"')
source = source.replace("#ifdef __QNXNTO__", "#if 1")
boundary("inline uint32_t word(", "return fixtureWord(p);")
boundary("inline void* pointer(", "return fixturePointer(p);")
boundary("inline uint32_t nowMs(", "return __atomic_load_n(&fixtureNow, __ATOMIC_ACQUIRE);")
boundary("inline const char* typeName(", 'return p == fixtureApp ? "15CHmiAppProcUnit" : "14CHmiICProcUnit";')
boundary("inline compatibility::Identity identifyHmi(", r'''compatibility::Identity out;
    ++fixtureIdentityChecks;
    __atomic_store_n(&fixtureIdentityEntered,1,__ATOMIC_RELEASE);
    if (fixtureIdentityKind==3) while (!state.stopping) usleep(1000);
    snprintf(out.firmware,sizeof(out.firmware),"%s",fixtureIdentityKind==1 ? "unknown firmware" : kBuild66.firmware);
    snprintf(out.sha256,sizeof(out.sha256),"%s",fixtureIdentityKind==2 ? "unknown fingerprint" : kBuild66.hmiSha256);
    out.processBound=fixtureIdentityKind!=4; out.arm32Executable=true; return out;''')
boundary("inline bool runtimeProfile(", "++fixtureRuntimeChecks; return fixtureRuntimeValid && identity.processBound && identity.arm32Executable;")
boundary("inline bool saveCompatibilityReport(", "fixtureReport=report; return true;")
boundary("inline void* findIC(", "return fixtureIC;")
boundary("inline bool readRecord(", "out = fixtureRecord(); return __atomic_load_n(&fixtureInputValid, __ATOMIC_ACQUIRE);")
source = source.replace("((CurrentWindow)addresses().currentWindow)(app)", "fixtureCurrentWindow(app)")
source = source.replace("((GetWindow)addresses().getWindow)", "fixtureLookupWindow")
source = source.replace("((ShowWindow)addresses().showWindow)", "fixtureShowWindow")
source = source.replace("((RestoreWindow)addresses().restoreWindow)", "fixtureRestoreWindow")
source = source.replace("((IsAudioWindow)addresses().isAudioWindow)", "fixtureIsAudioWindow")
source = source.replace("(const uint32_t*)(addresses().inputVtable - 8)", "fixtureInputVtable")
source = source.replace("(NativeInput)addresses().inputHandler", "fixtureNativeInput")
source = source.replace("((SetText)addresses().setText)", "fixtureSetText")
source = source.replace("((HighUpdate)addresses().highUpdate)", "fixtureHighUpdate")
source = source.replace("(const uint32_t*)(addresses().contentVtable-8)", "fixtureVtable")
source = source.replace("(const uint32_t*)(addresses().infoVtable-8)", "fixtureInfoVtable")
source = source.replace("(const uint32_t*)(addresses().positionVtable-8)", "fixturePositionVtable")
source = source.replace("(Publish)addresses().publishContent", "fixturePublish")
source = source.replace("((PublishInfo)addresses().publishPosition)", "fixturePublishPosition")
source = source.replace("((PublishInfo)addresses().publishInfo)", "fixturePublishInfo")

prefix = r'''
#include "audio/native_media_record.hpp"
#include <assert.h>
#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <map>
#include <string>
#include <vector>

static unsigned char fixtureOwnerBytes[1024], fixtureRows[72], fixtureAppBytes[2304], fixtureICBytes[1024];
static unsigned char fixtureHandleBytes[64], fixtureRootBytes[64], fixtureInputBytes[32], fixtureForeignInputBytes[32];
static void* fixtureOwner = fixtureOwnerBytes;
static void* fixtureGlobalOwner = fixtureOwnerBytes;
static void* fixtureApp = fixtureAppBytes;
static void* fixtureIC = fixtureICBytes;
static void* fixtureCurrent = fixtureApp;
static uint32_t fixtureVtable[20], fixtureInfoVtable[16], fixturePositionVtable[16], fixtureNow = 1000;
static uint32_t fixtureInputVtable[12], fixtureLookupMethod=0x0236d4c8;
static unsigned fixtureNativeInputCalls, fixtureNativeSourceActions, fixtureWindowShows, fixtureWindowRestores;
static unsigned fixtureLastInputKey, fixtureFactoryWindow=0xc49d;
static bool fixtureLastInputDown, fixtureLastInputFlag, fixtureNativeInputResult, fixtureRootAvailable=true;
static void* fixtureLastInputAuxiliary;
static uint32_t fixtureWindow = 0xc495;
static pthread_t fixtureMain;
static bool fixturePumpEnabled = true;
static unsigned fixtureUpdates, fixturePublishes, fixturePins;
static unsigned fixtureReads;
static int fixtureIdentityKind;
static int fixtureIdentityEntered;
static unsigned fixtureIdentityChecks;
static unsigned fixtureRuntimeChecks;
static unsigned fixturePrivateReads;
static bool fixtureRuntimeValid=true;
static std::string fixtureReport;
static int fixtureInputValid = 1;
static uint16_t fixtureSubs[3][2] = {{0x1234,0x5678},{0x1234,0x5678},{0x1234,0x5678}};
static unsigned fixtureSubCount[3] = {2,2,2};
static unsigned fixtureFailKind, fixtureFailRemaining;
static bool fixtureSerializeFailure, fixtureNativeFailure;
struct Publication {
    unsigned kind, first, selector, mode, destination, generation, count, focus;
    bool shadow, dirtyBefore, succeeded;
    std::vector<uint16_t> title, artist;
};
static std::vector<Publication> fixtureCalls, fixtureFrames;
static pthread_mutex_t fixtureMutex = PTHREAD_MUTEX_INITIALIZER;
static nbt::NativeMediaSnapshot fixtureInput;
static uint32_t fixtureWord(uintptr_t);
static void* fixturePointer(uintptr_t);
static bool fixtureBuild();
static unsigned fixtureCurrentWindow(void*);
static void* fixtureLookupWindow(void*, unsigned);
static void fixtureShowWindow(void*, unsigned, unsigned);
static void fixtureRestoreWindow(void*, bool);
static bool fixtureIsAudioWindow(unsigned);
static bool fixtureNativeInput(void*, unsigned, bool, bool, void*);
static nbt::NativeMediaSnapshot fixtureRecord();
static bool fixtureSetText(void*, unsigned, const void*);
static bool fixtureHighUpdate();
static int fixturePublish(void*, unsigned, unsigned, unsigned, unsigned);
static int fixturePublishPosition(void*, unsigned, unsigned);
static int fixturePublishInfo(void*, unsigned, unsigned);
static void* fixtureDlsym(void*, const char*);
static void* fixtureDlopen(const char*, int);
static int fixtureDlclose(void*);
static int fixtureSleep(unsigned);
#define dlsym fixtureDlsym
#define dlopen fixtureDlopen
#define dlclose fixtureDlclose
#define usleep fixtureSleep
'''

suffix = r'''
#undef dlsym
#undef dlopen
#undef dlclose
#undef usleep
using namespace nbt::native_media;
using namespace nbt::native_media::detail;

struct String { std::vector<uint16_t> text; unsigned refs; };
static std::map<uint32_t, String> fixtureStrings;
static uint32_t fixtureNextString = 0;
static void fixtureCtor(void* p, const uint16_t* s) {
    String value; value.refs = 1;
    while (*s) value.text.push_back(*s++);
    value.text.push_back(0);
    fixtureStrings[++fixtureNextString] = value;
    *(uint32_t*)p = fixtureNextString;
}
static void fixtureCopy(void* to, const void* from) {
    const uint32_t id = *(const uint32_t*)from;
    assert(fixtureStrings.count(id));
    ++fixtureStrings[id].refs; *(uint32_t*)to = id;
}
static void fixtureDtor(void* p) {
    uint32_t& id = *(uint32_t*)p;
    assert(fixtureStrings.count(id) && fixtureStrings[id].refs);
    if (!--fixtureStrings[id].refs) fixtureStrings.erase(id);
    id = 0;
}
static bool fixtureEqual(const void* a, const void* b) {
    return fixtureStrings.at(*(const uint32_t*)a).text == fixtureStrings.at(*(const uint32_t*)b).text;
}
static uint32_t fixtureWord(uintptr_t p) {
    ++fixturePrivateReads;
    // Native memory is simulated independently of the selected profile.
    const uintptr_t bases[] = {(uintptr_t)fixtureOwner, (uintptr_t)fixtureRows,
        (uintptr_t)fixtureApp, (uintptr_t)fixtureIC, (uintptr_t)fixtureHandleBytes,
        (uintptr_t)fixtureRootBytes, (uintptr_t)fixtureInputBytes, (uintptr_t)fixtureForeignInputBytes};
    const size_t sizes[] = {sizeof(fixtureOwnerBytes), sizeof(fixtureRows),
        sizeof(fixtureAppBytes), sizeof(fixtureICBytes), sizeof(fixtureHandleBytes),
        sizeof(fixtureRootBytes), sizeof(fixtureInputBytes), sizeof(fixtureForeignInputBytes)};
    if (p==0x02ec21e0+0xe8) return fixtureLookupMethod;
    for (unsigned i=0;i!=sizeof(bases)/sizeof(*bases);++i) {
        if (p >= bases[i] && p <= bases[i]+sizes[i]-4) {
            uint32_t out; memcpy(&out, (void*)p, 4); return out;
        }
    }
    return 0xe58432e8;
}
static void* fixturePointer(uintptr_t p) {
    ++fixturePrivateReads;
    if (p == 0x038302c0 + 0xd4) return fixtureGlobalOwner;
    if (p == (uintptr_t)fixtureHandleBytes) return (void*)(uintptr_t)fixtureWord(p);
    const uintptr_t addresses[] = {(uintptr_t)fixtureOwner+0x33c+0x30, (uintptr_t)fixtureIC+0x3e8,
        (uintptr_t)fixtureApp+0x18, (uintptr_t)fixtureApp+0x2e8, (uintptr_t)fixtureRootBytes+0x20};
    void* values[] = {fixtureRows,fixtureApp,fixtureHandleBytes,fixtureApp,fixtureInputBytes};
    for (unsigned i=0;i!=sizeof(addresses)/sizeof(*addresses);++i) {
        if (p == addresses[i]) {
            const uint32_t value=fixtureWord(p);
            if (!value) return 0;
            assert(value==(uint32_t)(uintptr_t)values[i]);
            return values[i];
        }
    }
    const unsigned offsets[] = {0x33c,0x374,0x2ec};
    for (unsigned i=0;i!=3;++i) {
        if (p == (uintptr_t)fixtureOwner+offsets[i]+0x1c) return fixtureSubs[i];
        if (p == (uintptr_t)fixtureOwner+offsets[i]+0x20) return fixtureSubs[i]+fixtureSubCount[i];
    }
    assert(false); return 0;
}
static bool fixtureBuild() {
    state.profile=&kBuild66;
    state.ctor = fixtureCtor; state.copy = fixtureCopy;
    state.dtor = fixtureDtor; state.equal = fixtureEqual; return true;
}
static unsigned fixtureCurrentWindow(void* app) {
    assert(app==fixtureApp);
    return fixtureWindow;
}
static void* fixtureLookupWindow(void* handle, unsigned window) {
    assert(fixtureCurrent==fixtureIC && handle==fixtureHandleBytes && window==0xc352);
    return fixtureRootAvailable ? fixtureRootBytes : 0;
}
static bool fixtureIsAudioWindow(unsigned window) {
    // Build66's native tables contain radio/Active, but not the CarPlay C49D window.
    return window==0xc364 || window==0xc43c || window==0xc43d;
}
static bool fixtureNativeInput(void* controller, unsigned key, bool down, bool flag, void* auxiliary) {
    assert(controller==fixtureInputBytes && fixtureCurrent==fixtureIC);
    ++fixtureNativeInputCalls; fixtureLastInputKey=key; fixtureLastInputDown=down;
    fixtureLastInputFlag=flag; fixtureLastInputAuxiliary=auxiliary;
    return fixtureNativeInputResult;
}
static nbt::NativeMediaSnapshot fixtureRecord() {
    pthread_mutex_lock(&fixtureMutex);
    const nbt::NativeMediaSnapshot record = fixtureInput;
    pthread_mutex_unlock(&fixtureMutex);
    __atomic_fetch_add(&fixtureReads,1,__ATOMIC_RELEASE);
    return record;
}
static bool fixtureSetText(void* content, unsigned index, const void* text) {
    assert(content == (char*)fixtureOwner + 0x33c && index < 2 && fixtureCurrent == fixtureIC);
    void* row = fixtureRows + index * 24 + 16;
    if (fixtureEqual(row, text)) return false;
    fixtureDtor(row); fixtureCopy(row, text);
    *((unsigned char*)content + 0x1a) = 1;
    return true;
}
static std::vector<uint16_t> fixtureString(uint32_t id) { return fixtureStrings.at(id).text; }
static void* fixtureProperty(unsigned kind) {
    return (char*)fixtureOwner+(kind==1 ? 0x33c : kind==2 ? 0x374 : 0x2ec);
}
static int fixturePublishProperty(void* property, unsigned kind, unsigned first,
                                  unsigned selector, unsigned mode, unsigned destination) {
    assert(fixtureCurrent==fixtureIC);
    Publication out = {};
    out.kind=kind; out.first=first; out.selector=selector; out.mode=mode; out.destination=destination;
    out.shadow=property!=fixtureProperty(kind); out.dirtyBefore=byte(property,0x1a)!=0; out.succeeded=true;
    out.generation=byte(property,kind==1 ? 0x34 : 0x28);
    if (kind==1) {
        out.count=byte(property,0x2c);
        // The production frame encodes an ARM32 pointer. Recover its actual host address from its container,
        // while still checking the low 32 bits that the native ABI serializes.
        const uint32_t* rows=out.count ? (out.shadow ? ((Frame*)property)->rows : (const uint32_t*)fixtureRows) : 0;
        if (out.count) assert(((const uint32_t*)property)[0x30/4]==(uint32_t)(uintptr_t)rows);
        if (out.shadow && out.count) {
            const uint32_t expected[18]={1,3,1,0,rows[4],2, 2,2,1,0,rows[10],0, 3,3,1,0,rows[16],1};
            assert(out.count==3 && !memcmp(rows,expected,sizeof(expected)));
            assert(fixtureString(rows[4]).size()==1 && fixtureString(rows[16]).size()==1);
        } else assert(out.count==0 || out.count==2);
        out.title=out.count ? fixtureString(rows[(out.shadow ? 1 : 0)*6+4]) : std::vector<uint16_t>(1,0);
        // Preserve the native boundary's error return for unsupported selectors and absent row IDs.
        if (mode==0 && (selector==1 || selector>7 || first>out.count)) out.succeeded=false;
    } else if (kind==2) {
        out.count=((const uint16_t*)property)[0x2a/2];
        out.focus=((const uint16_t*)property)[0x2e/2];
        if (out.shadow) assert((out.count==0 || out.count==3) && ((const uint16_t*)property)[0x2c/2]==0);
    } else {
        out.artist=fixtureString(((const uint32_t*)property)[0x38/4]);
        if (out.shadow) {
            assert(((const uint32_t*)property)[0x2c/4]==3 && ((const uint32_t*)property)[0x44/4]==4);
            assert(((const uint32_t*)property)[0x48/4]==3 && byte(property,0x4c)==1);
            assert(((const uint32_t*)property)[0x3c/4]==((const uint32_t*)fixtureProperty(3))[0x3c/4]);
        }
    }
    if (mode==1 && out.shadow) {
        // No original flag may be committed before the complete Content/Position/Info transaction succeeds.
        for (unsigned i=1;i!=4;++i) assert(byte(fixtureProperty(i),0x1a)==1);
    }
    if ((out.shadow || fixtureNativeFailure) && mode==1 && fixtureFailKind==kind && fixtureFailRemaining) {
        --fixtureFailRemaining; out.succeeded=false;
    }
    fixtureCalls.push_back(out); ++fixturePublishes;
    const bool serializationFailed=!out.succeeded && (mode==0 || fixtureSerializeFailure);
    if (!serializationFailed && (mode==0 || (out.dirtyBefore && fixtureSubCount[kind-1]))) fixtureFrames.push_back(out);
    if (mode==1 && out.dirtyBefore && !serializationFailed) dirty(property,0); // Transport failure still consumes dirty.
    return out.succeeded ? 1 : 0;
}
static int fixturePublish(void* p, unsigned first, unsigned selector, unsigned mode, unsigned destination) {
    return fixturePublishProperty(p,1,first,selector,mode,destination);
}
static int fixturePublishPosition(void* p, unsigned mode, unsigned destination) {
    return fixturePublishProperty(p,2,0,0,mode,destination);
}
static int fixturePublishInfo(void* p, unsigned mode, unsigned destination) {
    return fixturePublishProperty(p,3,0,0,mode,destination);
}
static bool fixtureHighUpdate() {
    assert(fixtureCurrent == fixtureIC);
    ++fixtureUpdates;
    // Verified Build66 02352850..28C4: Content dirty advances the byte counter before syncing all properties.
    // Do not force it here: cursor-only changes must be preseeded by the production timer.
    unsigned char generation=byte(fixtureProperty(1),0x34);
    if (byte(fixtureProperty(1),0x1a)) ++generation;
    *((unsigned char*)fixtureProperty(1)+0x34)=generation;
    for (unsigned kind=2;kind!=4;++kind) {
        if (byte(fixtureProperty(kind),0x28)!=generation) dirty(fixtureProperty(kind),1);
        *((unsigned char*)fixtureProperty(kind)+0x28)=generation;
    }
    publishHook(fixtureProperty(1),0,0,1,0xffff);
    fixturePublishPosition(fixtureProperty(2),1,0xffff);
    fixturePublishInfo(fixtureProperty(3),1,0xffff);
    return true;
}
typedef void (*Callback)(void*, unsigned, unsigned, unsigned short);
struct Event { void* object; Callback fn; };
static std::vector<Event> fixtureEvents;
static int fixtureSetTimer(void*, void* object, void* fn, int adjustment, unsigned, unsigned, unsigned short) {
    assert(!adjustment);
    Event event = { object, (Callback)fn };
    pthread_mutex_lock(&fixtureMutex); fixtureEvents.push_back(event); pthread_mutex_unlock(&fixtureMutex);
    return 1;
}
static bool fixturePump() {
    pthread_mutex_lock(&fixtureMutex);
    if (fixtureEvents.empty()) { pthread_mutex_unlock(&fixtureMutex); return false; }
    const Event event = fixtureEvents.front(); fixtureEvents.erase(fixtureEvents.begin());
    pthread_mutex_unlock(&fixtureMutex);
    void* old = fixtureCurrent; fixtureCurrent = fixtureIC;
    event.fn(event.object, 0, 0, 0); fixtureCurrent = old; return true;
}
static int fixtureSleep(unsigned) {
    if (pthread_equal(pthread_self(), fixtureMain) && fixturePumpEnabled) fixturePump();
    return usleep(1000);
}
static void* fixtureGetUnit() { return fixtureCurrent; }
static void fixtureNativeCtor() {}
static void fixtureMutexOp(void*) {}
static void* fixtureNext(void*) { return 0; }
static void* fixtureGetTimer(void*) { return fixtureIC; }
static void* fixtureDlsym(void*, const char* name) {
    if (!strcmp(name,kBuild66Exports[kStringCtor].name)) return (void*)fixtureCtor;
    if (!strcmp(name,kBuild66Exports[kStringCopy].name)) return (void*)fixtureCopy;
    if (!strcmp(name,kBuild66Exports[kStringDtor].name)) return (void*)fixtureDtor;
    if (!strcmp(name,kBuild66Exports[kStringEqual].name)) return (void*)fixtureEqual;
    if (!strcmp(name, "_Z14getHmiProcUnitv")) return (void*)fixtureGetUnit;
    if (!strcmp(name, "_ZN8COSMutex4takeEv") || !strcmp(name, "_ZN8COSMutex4giveEv")) return (void*)fixtureMutexOp;
    if (!strcmp(name, "_ZSt18_Rb_tree_incrementPSt18_Rb_tree_node_base")) return (void*)fixtureNext;
    if (!strcmp(name, "_ZN9CHmiTimer9_setTimerEPvM15CDelegateTargetFvjjtEjjt")) return (void*)fixtureSetTimer;
    if (!strcmp(name, "_ZN12CHmiProcUnitC1ER18CHmiMainDispatcherh")) return (void*)fixtureNativeCtor;
    if (!strcmp(name, "nbtNativeMediaLibraryAnchor")) return (void*)nbtNativeMediaLibraryAnchor;
    assert(false); return 0;
}
static void* fixtureDlopen(const char*, int) { ++fixturePins; return fixtureIC; }
static int fixtureDlclose(void*) { assert(false); return 0; }
static void fixtureSetInput(bool active, const char* song = "Трек", const char* artist = "Автор") {
    pthread_mutex_lock(&fixtureMutex);
    fixtureInput.active = active; fixtureInput.updatedMs = fixtureNow;
    fixtureInput.writerPid=77; ++fixtureInput.sequence;
    strcpy(fixtureInput.song, song); strcpy(fixtureInput.artist, artist);
    pthread_mutex_unlock(&fixtureMutex);
}
static bool fixtureText(unsigned row, const char* text) {
    uint16_t out[26]; const size_t n = nbt::nativeMediaText(text,out);
    return fixtureStrings.at(*(uint32_t*)(fixtureRows + row*24 + 16)).text == std::vector<uint16_t>(out,out+n+1);
}
static void fixtureWait(bool active) {
    for (unsigned i = 0; i != 1000; ++i) {
        fixturePump();
        if (active ? fixtureText(0,"Трек") && fixtureText(1,"Автор") : fixtureText(0,"Factory title") && fixtureText(1,"Factory artist")) return;
        usleep(1000);
    }
    assert(false);
}
static void fixtureFactoryRow(unsigned row, const char* value) {
    uint16_t out[26]; nbt::nativeMediaText(value,out);
    uint32_t text; fixtureCtor(&text,out);
    void* old = fixtureCurrent; fixtureCurrent = fixtureIC;
    fixtureSetText((char*)fixtureOwner + 0x33c,row,&text);
    fixtureCurrent = old; fixtureDtor(&text);
}
static void fixtureShowWindow(void* app, unsigned window, unsigned timeout) {
    assert(fixtureCurrent==fixtureIC && app==fixtureApp && window==0xc495 && timeout==4000);
    ++fixtureWindowShows; fixtureWindow=window;
    if (*(uint32_t*)(fixtureRows+64)) fixtureDtor(fixtureRows+64);
    fixtureOwnerBytes[0x368]=2;
    fixtureFactoryRow(0,"Factory title"); fixtureFactoryRow(1,"Factory artist");
    ((uint32_t*)fixtureProperty(3))[0x2c/4]=0;
    ((uint32_t*)fixtureProperty(3))[0x44/4]=1;
    ((uint32_t*)fixtureProperty(3))[0x48/4]=2;
    for (unsigned kind=1;kind!=4;++kind) dirty(fixtureProperty(kind),1);
    assert(fixtureHighUpdate());
}
static void fixtureRestoreWindow(void* app, bool flag) {
    assert(fixtureCurrent==fixtureIC && app==fixtureApp && !flag);
    ++fixtureWindowRestores; fixtureWindow=fixtureFactoryWindow;
    fixtureOwnerBytes[0x368]=2;
    fixtureFactoryRow(0,"Current native title"); fixtureFactoryRow(1,"Current native artist");
    for (unsigned kind=1;kind!=4;++kind) dirty(fixtureProperty(kind),1);
    assert(fixtureHighUpdate());
}
static void fixtureCloseWindow() {
    fixtureWindow=0; fixtureOwnerBytes[0x368]=0;
    fixtureFactoryRow(0,""); fixtureFactoryRow(1,"");
    for (unsigned offset=0x2a;offset!=0x30;offset+=2)
        *(uint16_t*)((char*)fixtureProperty(2)+offset)=0;
    *(uint16_t*)((char*)fixtureProperty(2)+0x2a)=2; // The native empty list retains the factory two-position model.
    ((uint32_t*)fixtureProperty(3))[0x2c/4]=0;
    ((uint32_t*)fixtureProperty(3))[0x44/4]=1;
    ((uint32_t*)fixtureProperty(3))[0x48/4]=2;
    const unsigned labels[]={0x38,0x3c}; const uint16_t empty[]={0};
    for (unsigned i=0;i!=2;++i) {
        void* label=(char*)fixtureProperty(3)+labels[i]; fixtureDtor(label); fixtureCtor(label,empty);
    }
}
static bool fixtureDispatchInput(unsigned key, bool down=true, bool flag=false, void* auxiliary=0) {
    assert(fixtureCurrent==fixtureIC);
    const uint32_t vptr=fixtureWord((uintptr_t)fixtureInputBytes);
    bool consumed;
    if (vptr==(uint32_t)(uintptr_t)(state.inputVtable+2)) {
        assert(state.inputVtable[5]==(uint32_t)(uintptr_t)&inputHook);
        consumed=inputHook(fixtureInputBytes,key,down,flag,auxiliary);
    } else {
        assert(vptr==0x02ec3a10);
        consumed=fixtureNativeInput(fixtureInputBytes,key,down,flag,auxiliary);
    }
    // The real IC MFL callback opens the selected factory source when the controller did not consume it.
    if (!consumed && (key==54 || key==55 || (key==56 && down))) {
        ++fixtureNativeSourceActions; fixtureWindow=fixtureFactoryWindow;
    }
    return consumed;
}
static void fixtureInit() {
    fixtureMain = pthread_self();
    uint32_t ownerVptr=0x02c98cd0, infoVptr=0x02ec0068, contentVptr=0x02ec0178, positionVptr=0x02ec0028;
    memcpy(fixtureOwnerBytes,&ownerVptr,4); memcpy(fixtureOwnerBytes+0x2ec,&infoVptr,4);
    memcpy(fixtureOwnerBytes+0x33c,&contentVptr,4); memcpy(fixtureOwnerBytes+0x374,&positionVptr,4);
    fixtureVtable[1]=0x02ec0284; fixtureVtable[18]=0x0235b634;
    fixtureInfoVtable[1]=0x02ec02b4; fixtureInfoVtable[14]=0x0235afc0;
    fixturePositionVtable[1]=0x02ec0250; fixturePositionVtable[8]=0x02359b54;
    fixturePositionVtable[14]=0x02359b6c; fixturePositionVtable[15]=0x01f7439c;
    static void* timers[4] = {0,0,0,(void*)fixtureGetTimer};
    *(void***)fixtureIC = timers;
    *(uint32_t*)(fixtureICBytes+0x3e8)=(uint32_t)(uintptr_t)fixtureApp;
    *(uint32_t*)fixtureAppBytes=0x02c8e9d0;
    *(uint32_t*)(fixtureAppBytes+0x18)=(uint32_t)(uintptr_t)fixtureHandleBytes;
    *(uint32_t*)(fixtureAppBytes+0x2e8)=(uint32_t)(uintptr_t)fixtureApp;
    *(uint32_t*)(fixtureAppBytes+0x69c)=0x02c8f858;
    *(uint32_t*)(fixtureAppBytes+0x6d8)=fixtureWindow==0xc495 ? 49 : 20;
    *(uint32_t*)(fixtureAppBytes+0x824)=0x2c;
    *(uint32_t*)fixtureHandleBytes=0x02ec21e0;
    *(uint32_t*)fixtureRootBytes=0x02ec21e0;
    *(uint32_t*)(fixtureRootBytes+0x20)=(uint32_t)(uintptr_t)fixtureInputBytes;
    *(uint32_t*)fixtureInputBytes=0x02ec3a10;
    const uint32_t inputWords[12]={0,0x02ec3a68,0x02377848,0x023778f0,0x023774b8,0x0237773c,
        0x02377948,0x023774c4,0x02377958,0x023774d4,0x023774e0,0x023774ec};
    memcpy(fixtureInputVtable,inputWords,sizeof(inputWords));
    for (unsigned i=0;i!=2;++i) {
        uint32_t* r=(uint32_t*)(fixtureRows+i*24);
        r[0]=i+1; r[1]=2; r[2]=r[3]=1; r[5]=0;
    }
    ((uint32_t*)fixtureProperty(1))[0x30/4]=(uint32_t)(uintptr_t)fixtureRows;
    *((unsigned char*)fixtureProperty(1)+0x2c)=2;
    *((unsigned char*)fixtureProperty(1)+0x34)=19;
    *((unsigned char*)fixtureProperty(1)+0x35)=1;
    *((unsigned char*)fixtureProperty(2)+0x28)=19;
    ((uint16_t*)fixtureProperty(2))[0x2a/2]=2;
    *((unsigned char*)fixtureProperty(3)+0x28)=19;
    ((uint32_t*)fixtureProperty(3))[0x2c/4]=fixtureWindow==0xc495 ? 0 : 3;
    ((uint32_t*)fixtureProperty(3))[0x44/4]=1;
    ((uint32_t*)fixtureProperty(3))[0x48/4]=fixtureWindow==0xc495 ? 2 : 3;
    *((unsigned char*)fixtureProperty(3)+0x4c)=1;
    // Nonzero padding proves generation comparisons use bytes, rather than ARM word/halfword loads.
    *((unsigned char*)fixtureProperty(3)+0x29)=0xa1;
    *((unsigned char*)fixtureProperty(2)+0x29)=0xb1;
    *((unsigned char*)fixtureProperty(1)+0x36)=0xc1;
    for (unsigned k=1;k!=4;++k) {
        uint32_t* p=(uint32_t*)fixtureProperty(k);
        p[0x10/4]=0x12345678; p[0x1c/4]=0x22334455; p[0x20/4]=0x22334459;
    }
    uint16_t first[26], second[26]; nbt::nativeMediaText("Factory title",first); nbt::nativeMediaText("Factory artist",second);
    fixtureCtor(fixtureRows+16,first); fixtureCtor(fixtureRows+40,second);
    nbt::nativeMediaText("Factory device",first); fixtureCtor((char*)fixtureProperty(3)+0x38,first);
    nbt::nativeMediaText("Factory secondary",first); fixtureCtor((char*)fixtureProperty(3)+0x3c,first);
}
static void fixtureFinish() {
    fixtureDtor(fixtureRows+16); fixtureDtor(fixtureRows+40);
    fixtureDtor((char*)fixtureProperty(3)+0x38); fixtureDtor((char*)fixtureProperty(3)+0x3c);
    assert(fixtureStrings.empty());
}
static std::vector<uint16_t> fixtureExpected(const char* text) {
    uint16_t out[26]; const size_t n=nbt::nativeMediaText(text,out);
    return std::vector<uint16_t>(out,out+n+1);
}
static void fixtureDirectRecord(bool active=true) {
    fixtureSetInput(active);
    pthread_mutex_lock(&state.mutex); state.record=fixtureInput; pthread_mutex_unlock(&state.mutex);
    ++state.generation;
}
static void fixtureInstallDirect() {
    assert(fixtureBuild()); state.getUnit=fixtureGetUnit; state.setTimer=fixtureSetTimer;
    state.unit=fixtureIC; state.timer=fixtureIC;
    fixtureCurrent=fixtureIC; wake(); assert(fixturePump());
    assert(state.installed && !state.pending);
    fixtureCurrent=fixtureIC;
}
static void fixtureStopDirect() {
    state.stopping=1; wake();
    for (unsigned n=0;fixturePump();++n) assert(n<8);
    assert(!state.installed && state.stopped && !state.pending && !state.saved && !state.frameActive);
    assert(fixtureStrings.size()==4);
}
static void fixtureSeed() {
    assert(setTexts(fixtureOwner,&state.record));
    for (unsigned k=1;k!=4;++k) dirty(fixtureProperty(k),1);
}
static void fixtureNativeContext() {
    assert(!context());
    fixtureBuild(); state.unit=fixtureIC; fixtureCurrent=fixtureIC;
    assert(context()==fixtureOwner && context(fixtureProperty(1))==fixtureOwner);
    assert(!context(fixtureProperty(2)));
    state.unit=0; assert(!context()); state.unit=fixtureIC;
    fixtureGlobalOwner=0; assert(!context()); fixtureGlobalOwner=fixtureOwner;

    uint32_t* required[] = {(uint32_t*)fixtureOwner, (uint32_t*)fixtureProperty(1),
        (uint32_t*)fixtureProperty(2), (uint32_t*)fixtureProperty(3),
        (uint32_t*)fixtureApp, (uint32_t*)(fixtureAppBytes+0x69c)};
    for (unsigned i=0;i!=sizeof(required)/sizeof(*required);++i) {
        const uint32_t old=*required[i]; *required[i]^=1;
        assert(!context()); *required[i]=old; assert(context()==fixtureOwner);
    }
    uint32_t* pointers[] = {(uint32_t*)(fixtureOwnerBytes+0x36c),
        (uint32_t*)(fixtureICBytes+0x3e8), (uint32_t*)(fixtureAppBytes+0x18)};
    for (unsigned i=0;i!=sizeof(pointers)/sizeof(*pointers);++i) {
        const uint32_t old=*pointers[i]; *pointers[i]=0;
        assert(!context()); *pointers[i]=old; assert(context()==fixtureOwner);
    }

    // These captured native states are not the two placeholders the production adapter accepts.
    fixtureOwnerBytes[0x368]=0; assert(!context());
    uint32_t third[6]={3,2,1,1,0,0}; memcpy(fixtureRows+48,third,sizeof(third));
    fixtureOwnerBytes[0x368]=3; assert(!context());
    fixtureOwnerBytes[0x368]=2; assert(context()==fixtureOwner);
    for (unsigned row=0;row!=2;++row) {
        const unsigned offsets[]={0,4,8,12,20};
        for (unsigned i=0;i!=sizeof(offsets)/sizeof(*offsets);++i) {
            uint32_t* field=(uint32_t*)(fixtureRows+row*24+offsets[i]);
            const uint32_t old=*field; *field=old+1;
            assert(!context()); *field=old;
        }
    }

    const uint32_t window=fixtureWindow, mode=*(uint32_t*)(fixtureAppBytes+0x6d8);
    const uint32_t foreignWindows[]={0,0xc43c,0xc43d,0xc48d};
    for (unsigned i=0;i!=sizeof(foreignWindows)/sizeof(*foreignWindows);++i) {
        fixtureWindow=foreignWindows[i]; *(uint32_t*)(fixtureAppBytes+0x6d8)=50;
        assert(!context());
    }
    fixtureWindow=0xc491;
    *(uint32_t*)(fixtureAppBytes+0x6d8)=49; assert(!context());
    *(uint32_t*)(fixtureAppBytes+0x6d8)=50; assert(!context());
    *(uint32_t*)(fixtureAppBytes+0x6d8)=20; assert(context()==fixtureOwner);
    fixtureWindow=window; *(uint32_t*)(fixtureAppBytes+0x6d8)=mode;

    fixtureInstallDirect(); assert(context()==fixtureOwner);
    state.installed=0; assert(!context()); state.installed=1;
    for (unsigned kind=1;kind!=4;++kind) {
        uint32_t* vptr=(uint32_t*)fixtureProperty(kind);
        const uint32_t old=*vptr; *vptr^=1;
        assert(!context()); *vptr=old; assert(context()==fixtureOwner);
    }
    fixtureStopDirect(); fixtureFinish();
    puts("PASS production context: native memory, empty/three-row models, app/owner/vtables, source and priority guards");
}
static void fixtureAssertFrame(unsigned start, unsigned focus, unsigned gen) {
    assert(fixtureFrames.size()==start+3);
    for (unsigned i=0;i!=3;++i) {
        const Publication& f=fixtureFrames[start+i];
        assert(f.kind==i+1 && f.shadow && f.mode==1 && f.destination==0xffff && f.generation==gen);
    }
    assert(fixtureFrames[start].title==fixtureExpected("Трек"));
    assert(fixtureFrames[start+1].focus==focus);
    assert(fixtureFrames[start+2].artist==fixtureExpected("Автор"));
}
static void fixtureTransaction() {
    fixtureInstallDirect(); fixtureDirectRecord(); fixtureSeed();
    unsigned char before[1024], rows[48]; memcpy(before,fixtureOwnerBytes,sizeof(before)); memcpy(rows,fixtureRows,48);
    assert(publishHook(fixtureProperty(1),0,0,1,0xffff)==1);
    fixtureAssertFrame(0,3,19);
    assert(state.frameActive && state.presentedGeneration==19);
    unsigned char expected[1024]; memcpy(expected,before,sizeof(expected));
    for (unsigned k=1;k!=4;++k) expected[(char*)fixtureProperty(k)-(char*)fixtureOwner+0x1a]=0;
    assert(!memcmp(fixtureOwnerBytes,expected,sizeof(expected)) && !memcmp(fixtureRows,rows,48));
    const unsigned sent=fixtureFrames.size();
    fixturePublishPosition(fixtureProperty(2),1,0xffff); fixturePublishInfo(fixtureProperty(3),1,0xffff);
    assert(fixtureFrames.size()==sent); // Natural HighUpdate tail cannot repaint the factory two-row view.
    fixtureStopDirect(); fixtureFinish();
    puts("PASS shadow transaction: native order/generation/rows/title/header/focus/factory bytes/dirty commit");
}
static void fixtureGet() {
    fixtureInstallDirect(); fixtureDirectRecord();
    assert(publishHook(fixtureProperty(1),2,0,0,0x2244) && !fixtureCalls.back().shadow);
    assert(infoPublishHook(fixtureProperty(3),0,0x3344) && !fixtureCalls.back().shadow);
    fixtureFrames.clear(); fixtureCalls.clear(); fixtureSeed();
    assert(publishHook(fixtureProperty(1),0,0,1,0xffff));
    // Pending metadata must not make independently requested fields disagree with the last committed frame.
    strcpy(state.record.song,"Pending title"); strcpy(state.record.artist,"Pending artist");
    unsigned char before[1024]; memcpy(before,fixtureOwnerBytes,sizeof(before));
    for (unsigned first=0;first!=4;++first) {
        for (unsigned selector=0;selector!=9;++selector) {
            const bool valid=selector!=1 && selector<=7;
            assert((publishHook(fixtureProperty(1),first,selector,0,0x2244)!=0)==valid);
            const Publication& f=fixtureCalls.back();
            assert(f.shadow && f.first==first && f.selector==selector && f.mode==0 && f.destination==0x2244);
            assert(f.title==fixtureExpected("Трек"));
        }
    }
    assert(!publishHook(fixtureProperty(1),4,0,0,0x2244) && fixtureCalls.back().shadow);
    assert(infoPublishHook(fixtureProperty(3),0,0x3344));
    assert(fixtureCalls.back().shadow && fixtureCalls.back().artist==fixtureExpected("Автор"));
    assert(fixtureCalls.back().destination==0x3344 && !memcmp(before,fixtureOwnerBytes,sizeof(before)));
    ++*((unsigned char*)fixtureProperty(3)+0x28);
    assert(infoPublishHook(fixtureProperty(3),0,0x3344) && !fixtureCalls.back().shadow);
    assert(!publishHook(fixtureProperty(1),3,6,0,0x2244) && !fixtureCalls.back().shadow);
    *((unsigned char*)fixtureProperty(3)+0x28)=state.presentedGeneration;
    assert(infoPublishHook(fixtureProperty(3),1,0xffff) && !fixtureCalls.back().shadow);
    // Only Position publication is hooked; public Get still reaches the unchanged error-11 receiver.
    assert(state.positionVtable[8]==0x02359b54);
    fixtureStopDirect(); fixtureFinish();
    puts("PASS committed Get frame: row ID/selector/requestor/generation forwarding and no dirty mutation");
}
static int fixtureSubscribePosition(unsigned destination) {
    // Build66 CommonNotification's 01F73F44 calls virtual+30 in mode0, even for a duplicate subscription.
    assert(fixtureWord((uintptr_t)fixtureOwner+0x374)==(uint32_t)(uintptr_t)(state.positionVtable+2));
    assert(state.positionVtable[14]==(uint32_t)(uintptr_t)&positionPublishHook);
    assert(state.positionVtable[8]==0x02359b54);
    return positionPublishHook(fixtureProperty(2),0,destination);
}
static void fixturePositionSubscription() {
    fixtureInstallDirect(); fixtureDirectRecord();
    assert(fixtureSubscribePosition(0x3344) && !fixtureCalls.back().shadow && fixtureCalls.back().count==2);
    fixtureFrames.clear(); fixtureCalls.clear();
    state.record.cursor=nbt::kNativeMediaCursorNext; state.record.cursorMs=fixtureNow;
    fixtureSeed(); assert(publishHook(fixtureProperty(1),0,0,1,0xffff));
    assert(state.frameActive);
    const unsigned generation=state.presentedGeneration, updates=fixtureUpdates;
    // Native subscription bookkeeping may already have changed, but no factory presentation field may change.
    for (unsigned i=0;i!=3;++i) fixtureSubs[i][1]=0x3344;
    dirty(fixtureProperty(3),1); // Mixed original/shadow dirty values expose an accidental mode0 dirty commit.
    unsigned char before[1024], rows[48]; memcpy(before,fixtureOwnerBytes,sizeof(before)); memcpy(rows,fixtureRows,48);
    for (unsigned request=0;request!=2;++request) {
        const unsigned frames=fixtureFrames.size();
        assert(fixtureSubscribePosition(0x3344));
        const Publication& p=fixtureCalls.back();
        assert(p.kind==2 && p.shadow && p.mode==0 && p.destination==0x3344 && p.dirtyBefore);
        assert(p.count==3 && p.focus==3 && p.generation==generation);
        assert(fixtureFrames.size()==frames+1 && fixtureUpdates==updates && !state.pending);
        assert(!memcmp(before,fixtureOwnerBytes,sizeof(before)) && !memcmp(rows,fixtureRows,48));
    }
    ++*((unsigned char*)fixtureProperty(2)+0x28);
    assert(fixtureSubscribePosition(0x3344) && !fixtureCalls.back().shadow && fixtureCalls.back().count==2);
    *((unsigned char*)fixtureProperty(2)+0x28)=(unsigned char)generation;
    assert(positionPublishHook(fixtureProperty(2),1,0xffff) && !fixtureCalls.back().shadow);
    state.record.active=false;
    assert(fixtureSubscribePosition(0x3344) && !fixtureCalls.back().shadow && fixtureCalls.back().count==2);
    fixtureStopDirect(); fixtureFinish();
    puts("PASS Position initial/resubscription: cached count/generation/focus, unchanged bytes/dirty, native public Get receiver");
}
static void fixtureSubscribers(bool mismatch) {
    fixtureInstallDirect(); fixtureDirectRecord(); fixtureSeed();
    if (mismatch) fixtureSubs[2][1]++;
    else fixtureSubCount[1]=0;
    assert(publishHook(fixtureProperty(1),0,0,1,0xffff));
    assert(!state.frameActive && fixtureCalls.size()==1 && !fixtureCalls[0].shadow);
    assert(fixtureEvents.empty() && !state.recovering);
    fixtureStopDirect(); fixtureFinish();
    puts("PASS subscriber preflight: native fallback, no synthetic frame or retry loop");
}
static void fixtureCohortRecovery() {
    fixtureInstallDirect(); fixtureDirectRecord(); fixtureSubCount[1]=0;
    wake(); assert(fixturePump());
    assert(state.saved && !state.frameActive && state.handledGeneration==state.generation);
    const unsigned updates=fixtureUpdates, generation=state.generation;
    for (unsigned i=0;i!=3;++i) { wake(); assert(fixturePump()); }
    assert(fixtureUpdates==updates && !state.frameActive);
    fixtureSubCount[1]=2; ++fixtureSubs[1][1];
    assert(publishHook(fixtureProperty(1),0,0,0,0x2244));
    assert(!fixtureCalls.back().shadow && state.pending); assert(fixturePump());
    assert(fixtureUpdates==updates && !state.frameActive && !state.pending);
    fixtureSubs[1][1]=fixtureSubs[0][1];
    assert(publishHook(fixtureProperty(1),0,0,0,0x2244));
    assert(!fixtureCalls.back().shadow && state.pending && fixtureUpdates==updates);
    const unsigned frames=fixtureFrames.size(); assert(fixturePump());
    assert(state.generation==generation && fixtureUpdates==updates+1 && state.frameActive);
    fixtureAssertFrame(frames,3,byte(fixtureProperty(1),0x34));
    for (unsigned i=0;i!=3;++i) { wake(); assert(fixturePump()); }
    assert(fixtureUpdates==updates+1 && fixtureFrames.size()==frames+3 && !state.pending);
    fixtureStopDirect(); fixtureFinish();
    puts("PASS cohort recovery: native Get restores rich frame once without metadata/MFL changes; missing/mismatched/stable cohorts do not redraw");
}
static void fixtureFailure(unsigned kind, bool inTimer, bool serialization) {
    fixtureInstallDirect(); fixtureDirectRecord(); wake(); assert(fixturePump()); assert(state.frameActive);
    const unsigned failureStart=fixtureFrames.size();
    const unsigned failedGeneration=(unsigned char)(byte(fixtureProperty(1),0x34)+1);
    state.record.cursor=nbt::kNativeMediaCursorPrev; state.record.cursorMs=fixtureNow;
    ++state.generation;
    fixtureFailKind=kind; fixtureFailRemaining=1;
    fixtureSerializeFailure=serialization;
    if (inTimer) { wake(); assert(fixturePump()); }
    else {
        for (unsigned k=1;k!=4;++k) dirty(fixtureProperty(k),1);
        assert(fixtureHighUpdate());
    }
    assert(!state.frameActive && state.recovering && state.pending);
    assert(fixtureFailRemaining==0);
    // The native fallback is immediate, but complete repair must use one fresh native transaction.
    const unsigned updates=fixtureUpdates;
    assert(fixturePump());
    assert(fixtureUpdates==updates+1 && !state.recovering && !state.pending && !state.frameActive);
    assert(!fixturePump());
    unsigned nativeFresh=0;
    for (unsigned i=failureStart;i!=fixtureFrames.size();++i)
        if (!fixtureFrames[i].shadow && fixtureFrames[i].generation!=failedGeneration) ++nativeFresh;
    assert(nativeFresh==3);
    assert(!publishHook(fixtureProperty(1),3,0,0,0x2244) && !fixtureCalls.back().shadow);
    // A later external selection change can reactivate after the one-shot native repair.
    state.record.cursor=nbt::kNativeMediaCursorNext; state.record.cursorMs=fixtureNow;
    ++state.generation;
    const unsigned start=fixtureFrames.size(); wake(); assert(fixturePump());
    assert(state.frameActive); fixtureAssertFrame(start,3,byte(fixtureProperty(1),0x34));
    fixtureStopDirect(); fixtureFinish();
    puts("PASS partial failure: no commit/cache, exactly one fresh native recovery, later reactivation");
}
static void fixtureCursor() {
    fixtureInstallDirect(); fixtureDirectRecord();
    const nbt::NativeMediaCursor values[]={nbt::kNativeMediaCursorNone,nbt::kNativeMediaCursorPrev,
        nbt::kNativeMediaCursorNext,nbt::kNativeMediaCursorNone};
    unsigned previous=byte(fixtureProperty(1),0x34);
    for (unsigned i=0;i!=4;++i) {
        state.record.cursor=values[i]; state.record.cursorMs=fixtureNow;
        ++state.generation;
        const unsigned start=fixtureFrames.size(); wake(); assert(fixturePump());
        const unsigned gen=byte(fixtureProperty(1),0x34);
        assert(gen==(unsigned char)(previous+1)); previous=gen;
        fixtureAssertFrame(start,values[i]==nbt::kNativeMediaCursorPrev ? 1 : 3,gen);
        assert(!state.pending && !fixturePump());
    }
    fixtureStopDirect(); fixtureFinish();
    puts("PASS cursor-only changes: unchanged metadata, fresh native generation and no timer hot loop");
}
static void fixtureLifetime(const char* which) {
    fixtureInstallDirect(); fixtureDirectRecord(); wake(); assert(fixturePump()); assert(state.frameActive);
    if (!strcmp(which,"pause")) state.record.active=false;
    else if (!strcmp(which,"stale")) fixtureNow+=nbt::kMediaStaleMs;
    else if (!strcmp(which,"cursor-retained")) {
        state.record.cursor=nbt::kNativeMediaCursorNext; state.record.cursorMs=fixtureNow;
        ++state.generation;
        wake(); assert(fixturePump()); assert(state.presented.cursor==nbt::kNativeMediaCursorNext);
        fixtureNow+=4001; state.record.updatedMs=fixtureNow; // The popup closed; playback and its remembered button remain.
    }
    const unsigned start=fixtureFrames.size(); wake(); assert(fixturePump());
    if (!strcmp(which,"cursor-retained")) {
        assert(state.frameActive && state.presented.cursor==nbt::kNativeMediaCursorNext);
        assert(fixtureFrames.size()==start);
    } else {
        assert(!state.frameActive && fixtureText(0,"Factory title") && fixtureText(1,"Factory artist"));
        for (unsigned i=start;i!=fixtureFrames.size();++i) assert(!fixtureFrames[i].shadow);
    }
    assert(!state.pending); fixtureStopDirect(); fixtureFinish();
    puts("PASS pause/stale/closed popup: conditional factory restore and remembered button");
}
static void fixtureUnhook(unsigned lostKind) {
    fixtureInstallDirect(); fixtureDirectRecord(); wake(); assert(fixturePump());
    const uint32_t foreign=0x44556677;
    memcpy(fixtureProperty(lostKind),&foreign,4);
    fixtureStopDirect();
    const uint32_t native[]={0,0x02ec0178,0x02ec0028,0x02ec0068};
    for (unsigned kind=1;kind!=4;++kind)
        assert(fixtureWord((uintptr_t)fixtureProperty(kind))==(kind==lostKind ? foreign : native[kind]));
    fixtureFinish(); puts("PASS independent vtable ownership: restore only our remaining hook");
}
static void fixtureSnapshotFailure() {
    fixtureInstallDirect(); fixtureDirectRecord();
    pthread_mutex_lock(&state.mutex); wake(); assert(fixturePump());
    // No committed frame exists yet: retry once after the native timer delay, never recursively.
    assert(fixtureUpdates==0 && state.pending && fixtureEvents.size()==1);
    assert(infoPublishHook(fixtureProperty(3),0,0x3344) && !fixtureCalls.back().shadow);
    pthread_mutex_unlock(&state.mutex);
    fixtureFrames.clear();
    assert(fixturePump()); assert(state.frameActive && !state.pending && fixtureEvents.empty());
    const unsigned updates=fixtureUpdates, frames=fixtureFrames.size();
    pthread_mutex_lock(&state.mutex);
    assert(infoPublishHook(fixtureProperty(3),0,0x3344) && fixtureCalls.back().shadow);
    assert(positionPublishHook(fixtureProperty(2),0,0x3344) && fixtureCalls.back().shadow);
    assert(fixtureCalls.back().focus==3);
    assert(publishHook(fixtureProperty(1),2,0,0,0x3344) && fixtureCalls.back().shadow);
    assert(fixtureCalls.back().title==fixtureExpected("Трек"));
    assert(fixtureUpdates==updates && state.pending && fixtureEvents.size()==1);
    // A native transaction can also coincide with the reader's lock, including its native tail.
    for (unsigned kind=1;kind!=4;++kind) dirty(fixtureProperty(kind),1);
    const unsigned cachedStart=fixtureFrames.size();
    assert(fixtureHighUpdate()); assert(state.frameActive);
    fixtureAssertFrame(cachedStart,3,byte(fixtureProperty(1),0x34));
    for (unsigned i=frames;i!=fixtureFrames.size();++i) assert(fixtureFrames[i].shadow);
    pthread_mutex_unlock(&state.mutex);
    const unsigned resumed=fixtureFrames.size(); assert(fixturePump());
    assert(fixtureUpdates==updates+1 && state.frameActive && !state.pending && fixtureEvents.empty());
    assert(fixtureFrames.size()==resumed); // A queued retry after a cached transaction is not a metadata change.

    // Cached presentation is not a lease: its original TTL still expires while the reader is busy.
    fixtureNow=state.presented.updatedMs+nbt::kMediaStaleMs;
    pthread_mutex_lock(&state.mutex);
    assert(publishHook(fixtureProperty(1),2,0,0,0x3344) && !fixtureCalls.back().shadow);
    assert(positionPublishHook(fixtureProperty(2),0,0x3344) && !fixtureCalls.back().shadow);
    assert(infoPublishHook(fixtureProperty(3),0,0x3344) && !fixtureCalls.back().shadow);
    pthread_mutex_unlock(&state.mutex);
    assert(fixturePump()); assert(!state.frameActive && !state.pending);
    fixtureStopDirect(); fixtureFinish();
    puts("PASS busy snapshot: committed Get and broadcast frame without native flash; no cache before commit or after TTL");
}
static void fixtureOwnerMismatch() {
    fixtureInstallDirect(); fixtureDirectRecord(); wake(); assert(fixturePump());
    static unsigned char foreign[1024]; fixtureGlobalOwner=foreign;
    const unsigned sent=fixtureFrames.size(); wake(); assert(fixturePump());
    assert(!state.frameActive && !state.installed && fixtureFrames.size()==sent && !state.pending);
    // No cached native text is written through a stale owner. Discarded row references remain factory-owned.
    fixtureGlobalOwner=fixtureOwner;
    fixtureFactoryRow(0,"Factory title"); fixtureFactoryRow(1,"Factory artist");
    assert(fixtureStrings.size()==4); fixtureFinish(); puts("PASS owner replacement: no cached frame or stale native write");
}
static void fixtureRecoveryContext(const char* which) {
    fixtureInstallDirect(); fixtureDirectRecord(); wake(); assert(fixturePump()); assert(state.frameActive);
    fixtureFailKind=2; fixtureFailRemaining=1;
    state.record.cursor=nbt::kNativeMediaCursorPrev; state.record.cursorMs=fixtureNow;
    ++state.generation;
    wake(); assert(fixturePump()); assert(state.recovering && state.pending && !state.frameActive);
    const unsigned frames=fixtureFrames.size(), updates=fixtureUpdates;
    const uint32_t window=fixtureWindow;
    const bool ownerLost=!strcmp(which,"recovery-owner");
    const bool stopping=!strcmp(which,"recovery-context-stop");
    static unsigned char foreign[1024];
    if (ownerLost) fixtureGlobalOwner=foreign;
    else { fixtureWindow=0xc43d; fixtureAppBytes[0x8e2]=1; }
    if (stopping) state.stopping=1;
    assert(fixturePump());
    assert(!state.frameActive && !state.recovering && !state.pending && fixtureEvents.empty());
    assert(fixtureFrames.size()==frames && fixtureUpdates==updates && !fixturePump());
    if (ownerLost) {
        assert(!state.installed);
        // The previous native object was removed. Recreate its fixture storage, never restore through the lost owner.
        fixtureGlobalOwner=fixtureOwner;
        const uint32_t content=0x02ec0178, info=0x02ec0068, position=0x02ec0028;
        memcpy(fixtureOwnerBytes+0x33c,&content,4); memcpy(fixtureOwnerBytes+0x2ec,&info,4);
        memcpy(fixtureOwnerBytes+0x374,&position,4);
        fixtureFactoryRow(0,"Factory title"); fixtureFactoryRow(1,"Factory artist");
        assert(fixtureStrings.size()==4); fixtureFinish();
    } else if (stopping) {
        assert(state.stopped && !state.installed && !state.saved);
        fixtureWindow=window; fixtureAppBytes[0x8e2]=0; fixtureCurrent=fixtureApp; fixtureSetInput(false);
        assert(start(0)); // A completed cleanup must not leave a pending retry blocking restart.
        for (unsigned i=0;i!=30;++i) { fixturePump(); usleep(1000); }
        stop(); assert(state.stopped && !state.installed && !state.pending);
        fixtureFinish();
    } else {
        fixtureWindow=window; fixtureAppBytes[0x8e2]=0; fixtureStopDirect(); fixtureFinish();
    }
    puts("PASS recovery context loss: discard stale repair, no repeated timer, cleanup/restart remains available");
}
static unsigned fixtureReaderInput(uint32_t now, uint32_t eventMs, nbt::NativeMediaCursor cursor) {
    // Publish one complete input atomically; a separate fixtureSetInput()/cursor assignment could expose half a record.
    pthread_mutex_lock(&fixtureMutex);
    fixtureInput.active=true; fixtureInput.updatedMs=now; fixtureInput.writerPid=77;
    fixtureInput.cursor=cursor; fixtureInput.cursorMs=eventMs; ++fixtureInput.sequence;
    strcpy(fixtureInput.song,"Трек"); strcpy(fixtureInput.artist,"Автор");
    __atomic_store_n(&fixtureNow,now,__ATOMIC_RELEASE);
    const unsigned sequence=fixtureInput.sequence;
    pthread_mutex_unlock(&fixtureMutex);
    return sequence;
}
static void fixtureWaitReader(unsigned sequence, unsigned minimumReads, nbt::NativeMediaCursor effective) {
    unsigned completedAfter=0;
    for (unsigned i=0;i!=1000;++i) {
        fixturePump();
        pthread_mutex_lock(&state.mutex);
        const bool consumed=state.record.sequence==sequence && state.record.cursor==effective;
        pthread_mutex_unlock(&state.mutex);
        const unsigned reads=__atomic_load_n(&fixtureReads,__ATOMIC_ACQUIRE);
        if (consumed && !completedAfter) completedAfter=reads+2;
        // Wait for later passes after observing this exact record, even if old reads raced ahead before publication.
        if (consumed && reads>=minimumReads && reads>=completedAfter &&
            state.frameActive && !state.pending) return;
        usleep(1000);
    }
    assert(false);
}
static void fixtureReaderRefresh(bool selected) {
    const nbt::NativeMediaCursor cursor=selected ? nbt::kNativeMediaCursorNext : nbt::kNativeMediaCursorNone;
    unsigned sequence=fixtureReaderInput(1000,1000,cursor);
    assert(start(0)); fixtureWaitReader(sequence,3,nbt::kNativeMediaCursorNext);
    assert(state.presented.cursor==nbt::kNativeMediaCursorNext && state.presented.cursorMs==1000);

    unsigned reads=__atomic_load_n(&fixtureReads,__ATOMIC_ACQUIRE);
    unsigned updates=fixtureUpdates, frames=fixtureFrames.size();
    const unsigned previous=byte(fixtureProperty(1),0x34);
    // Repeating the same direction reopens the rich frame with its remembered selectable button.
    sequence=fixtureReaderInput(3500,3500,cursor);
    fixtureWaitReader(sequence,reads+3,nbt::kNativeMediaCursorNext); // No manual wake: only production reader() may schedule this transaction.
    assert(fixtureUpdates==updates+1 && state.presented.cursorMs==3500);
    const unsigned generation=byte(fixtureProperty(1),0x34);
    assert(generation==(unsigned char)(previous+1));
    fixtureAssertFrame(frames,3,generation);

    reads=__atomic_load_n(&fixtureReads,__ATOMIC_ACQUIRE);
    updates=fixtureUpdates; frames=fixtureFrames.size();
    sequence=fixtureReaderInput(6000,3500,cursor); // Playback heartbeat only: it must not reopen the popup.
    fixtureWaitReader(sequence,reads+3,nbt::kNativeMediaCursorNext);
    assert(fixtureUpdates==updates && fixtureFrames.size()==frames && state.presented.cursorMs==3500);

    reads=__atomic_load_n(&fixtureReads,__ATOMIC_ACQUIRE);
    sequence=fixtureReaderInput(7501,3500,cursor); // Popup timeout neither clears the button nor redraws.
    fixtureWaitReader(sequence,reads+3,nbt::kNativeMediaCursorNext);
    assert(fixtureUpdates==updates && fixtureFrames.size()==frames);
    assert(state.presented.cursor==nbt::kNativeMediaCursorNext && state.presented.cursorMs==3500);
    stop(); assert(state.stopped && !state.installed && !state.pending);
    assert(fixtureText(0,"Factory title") && fixtureText(1,"Factory artist"));
    fixtureFinish();
    puts("PASS actual reader: event reopens remembered button; heartbeat and popup timeout do not redraw");
}
static void fixtureIncompleteReader(bool validClear) {
    unsigned sequence=fixtureReaderInput(1000,1000,nbt::kNativeMediaCursorNone);
    assert(start(0)); fixtureWaitReader(sequence,3,nbt::kNativeMediaCursorNext);
    const unsigned frames=fixtureFrames.size(), updates=fixtureUpdates;
    unsigned reads=__atomic_load_n(&fixtureReads,__ATOMIC_ACQUIRE);
    __atomic_store_n(&fixtureInputValid,0,__ATOMIC_RELEASE);
    __atomic_store_n(&fixtureNow,1100,__ATOMIC_RELEASE);
    fixtureWaitReader(sequence,reads+4,nbt::kNativeMediaCursorNext);
    assert(state.frameActive && state.record.updatedMs==1000 && fixtureUpdates==updates && fixtureFrames.size()==frames);
    // The next complete title replaces the committed view without an intervening native placeholder.
    pthread_mutex_lock(&fixtureMutex);
    fixtureInput.updatedMs=1200; ++fixtureInput.sequence; sequence=fixtureInput.sequence;
    strcpy(fixtureInput.song,"Новый трек"); strcpy(fixtureInput.artist,"Новый автор");
    __atomic_store_n(&fixtureNow,1200,__ATOMIC_RELEASE);
    __atomic_store_n(&fixtureInputValid,1,__ATOMIC_RELEASE);
    pthread_mutex_unlock(&fixtureMutex);
    fixtureWaitReader(sequence,reads+6,nbt::kNativeMediaCursorNext);
    assert(!strcmp(state.presented.song,"Новый трек"));
    for(unsigned i=frames;i!=fixtureFrames.size();++i) assert(fixtureFrames[i].shadow);
    // Rejected reads cannot prolong freshness; a long interruption still restores factory rows.
    if (validClear) {
        fixtureSetInput(false);
        __atomic_store_n(&fixtureNow,1300,__ATOMIC_RELEASE);
    } else {
        __atomic_store_n(&fixtureInputValid,0,__ATOMIC_RELEASE);
        __atomic_store_n(&fixtureNow,1200+nbt::kMediaStaleMs,__ATOMIC_RELEASE);
    }
    for(unsigned i=0;i!=1000 && state.frameActive;++i) { fixturePump(); usleep(1000); }
    assert(!state.frameActive && fixtureText(0,"Factory title") && fixtureText(1,"Factory artist"));
    stop(); assert(state.stopped && !state.installed && !state.pending);
    fixtureFinish();
    puts("PASS actual reader: incomplete records retain frame without renewing TTL; fresh track updates directly; valid withdrawal remains immediate");
}
static unsigned fixtureCompatibilityRevision() {
    char summary[192]; return nbt::native_media::compatibilityStatus(summary,sizeof(summary));
}
static void fixtureWaitCompatibility(unsigned minimum) {
    for (unsigned i=0;i!=1000;++i) {
        fixturePump();
        if (fixtureCompatibilityRevision()>=minimum && !state.checkRequested) return;
        usleep(1000);
    }
    assert(false);
}
static void fixtureUnsupportedProfile(const char* which) {
    fixtureIdentityKind=!strcmp(which,"unknown-version") ? 1 : !strcmp(which,"unknown-hash") ? 2 : 4;
    fixtureSetInput(true); assert(start(0)); fixtureWaitCompatibility(2);
    assert(state.running && !state.profile && !state.unit && !state.installed && !state.pending);
    assert(fixtureFrames.empty() && fixtureUpdates==0 && fixtureRuntimeChecks==(fixtureIdentityKind==4?1u:0u));
    assert(fixturePrivateReads==0);
    assert(fixtureReport.find("runtime_verified=0")!=std::string::npos);
    if (fixtureIdentityKind!=4) assert(fixtureReport.find("matched_profile=none")!=std::string::npos);
    // Even a later successful diagnostic must not change the hook's startup decision.
    const unsigned revision=fixtureCompatibilityRevision(); fixtureIdentityKind=0;
    assert(requestCompatibilityCheck()); fixtureWaitCompatibility(revision+2);
    assert(!state.profile && !state.unit && !state.installed && !state.pending && fixtureFrames.empty());
    assert(fixtureReport.find("runtime_verified=1")!=std::string::npos);
    assert(fixtureReport.find("diagnostic-only; hook state unchanged")!=std::string::npos);
    assert(fixtureIdentityChecks==2);
    stop(); assert(state.stopped && !state.running); fixtureFinish();
    puts("PASS unknown fingerprint/version/binding: no private owner/timer/hook, later diagnostic cannot activate");
}
static void fixtureDiagnosticCheck() {
    fixtureSetInput(true); assert(start(0)); fixtureWait(true);
    for (unsigned i=0;i!=1000 && (state.pending || !state.frameActive);++i) {fixturePump();usleep(1000);}
    assert(state.installed && state.frameActive && !state.pending);
    const unsigned updates=fixtureUpdates, frames=fixtureFrames.size(), revision=fixtureCompatibilityRevision();
    unsigned char owner[1024];memcpy(owner,fixtureOwnerBytes,sizeof(owner));
    assert(requestCompatibilityCheck());fixtureWaitCompatibility(revision+2);
    assert(state.installed && state.frameActive && fixtureUpdates==updates && fixtureFrames.size()==frames);
    assert(!memcmp(owner,fixtureOwnerBytes,sizeof(owner)) && fixtureRuntimeChecks>=2);
    assert(fixtureReport.find("adapter_installed=1")!=std::string::npos);
    assert(fixtureIdentityChecks==1 && fixtureReport.find("identity_source=verified-startup")!=std::string::npos);
    stop();assert(state.stopped && !state.installed);fixtureFinish();
    puts("PASS diagnostic button: real worker report, no reinstall, generation, frame or key mutation");
}
static void fixtureCancelFingerprint() {
    fixtureIdentityKind=3;fixtureSetInput(true);assert(start(0));
    for (unsigned i=0;i!=1000 && !__atomic_load_n(&fixtureIdentityEntered,__ATOMIC_ACQUIRE);++i) usleep(1000);
    assert(fixtureIdentityEntered);stop();
    assert(state.stopped && !state.running && !state.installed && !state.pending && fixtureFrames.empty());
    fixtureFinish();puts("PASS fingerprint cancellation: app shutdown joins worker without private callbacks");
}
static void fixtureInputFrame(const char* title="Трек", const char* artist="Автор") {
    assert(fixtureFrames.size()>=3 && state.frameActive);
    const unsigned start=fixtureFrames.size()-3, generation=state.presentedGeneration;
    for (unsigned i=0;i!=3;++i) {
        assert(fixtureFrames[start+i].shadow && fixtureFrames[start+i].kind==i+1);
        assert(fixtureFrames[start+i].generation==generation);
    }
    assert(fixtureFrames[start].title==fixtureExpected(title));
    assert(fixtureFrames[start+2].artist==fixtureExpected(artist));
}
static void fixtureInputModel(unsigned window, unsigned count, unsigned mode) {
    fixtureWindow=window; fixtureOwnerBytes[0x368]=(unsigned char)count;
    *(uint32_t*)(fixtureAppBytes+0x6d8)=mode;
    fixtureFactoryRow(0,count==3 ? "Активно" : "Previous CarPlay title");
    fixtureFactoryRow(1,count==3 ? "Управление с рул." : "Previous CarPlay artist");
    if (count==3) {
        uint32_t* row=(uint32_t*)(fixtureRows+48); row[0]=3; row[1]=2; row[2]=row[3]=1; row[5]=0;
        uint16_t text[26]; nbt::nativeMediaText("колеса невозм.!",text); fixtureCtor(row+4,text);
    }
}
static void fixtureInputTakeover(const char* which) {
    fixtureInstallDirect(); assert(state.inputInstalled);
    const bool radio=!strcmp(which,"input-radio"), active=!strcmp(which,"input-active");
    fixtureFactoryWindow=radio ? 0xc364 : 0xc49d;
    fixtureInputModel(active ? 0xc43d : radio ? 0xc364 : 0, active ? 3 : 0, radio ? 1 : 44);
    fixtureDirectRecord();
    const uint32_t mode=fixtureWord((uintptr_t)fixtureApp+0x6d8), source=fixtureWord((uintptr_t)fixtureApp+0x824);
    assert(fixtureDispatchInput(55)); fixtureInputFrame();
    assert(fixtureWindow==0xc495 && fixtureWindowShows==1 && !fixtureNativeInputCalls && !fixtureNativeSourceActions);
    assert(fixtureWord((uintptr_t)fixtureApp+0x6d8)==mode && fixtureWord((uintptr_t)fixtureApp+0x824)==source);
    for (unsigned i=0;i!=12;++i)
        assert(state.inputVtable[i]==(i==5 ? (uint32_t)(uintptr_t)&inputHook : fixtureInputVtable[i]));
    int aux=7; fixtureNativeInputResult=true;
    assert(fixtureDispatchInput(12,false,true,&aux));
    assert(fixtureNativeInputCalls==1 && fixtureLastInputKey==12 && !fixtureLastInputDown &&
        fixtureLastInputFlag && fixtureLastInputAuxiliary==&aux && fixtureWindowShows==1);
    fixtureNativeInputResult=false;
    state.record.active=false; ++state.generation; wake(); assert(fixturePump());
    assert(!state.frameActive && !state.ownsInputWindow && fixtureWindowRestores==1);
    assert(fixtureWindow==fixtureFactoryWindow && fixtureText(0,"Current native title"));
    assert(!fixtureDispatchInput(54) && fixtureNativeSourceActions==1);
    fixtureInputModel(0,0,44); fixtureDirectRecord();
    state.record.writerPid=88; strcpy(state.record.song,"Latest AA title"); strcpy(state.record.artist,"Latest AA artist");
    ++state.generation; wake(); assert(fixturePump());
    assert(fixtureWindowShows==1); // Fresh metadata never opens a closed popup.
    assert(fixtureDispatchInput(54)); fixtureInputFrame("Latest AA title","Latest AA artist");
    assert(state.presented.writerPid==88 && fixtureNativeSourceActions==1 && fixtureWindowShows==2);
    fixtureStopDirect(); assert(fixtureWord((uintptr_t)fixtureInputBytes)==0x02ec3a10);
    fixtureFinish(); puts("PASS native input takeover: empty/CP/radio/Active, latest writer, source fields, foreign keys and factory restoration");
}
static void fixtureInputGuard(const char* which) {
    fixtureInstallDirect(); fixtureInputModel(0xc49d,0,44); fixtureDirectRecord();
    if (!strncmp(which,"input-priority",14)) fixtureAppBytes[0x8e2+(which[14]-'0')]=1;
    else if (!strcmp(which,"input-rear")) *(uint32_t*)(fixtureAppBytes+0x6d8)=50;
    else if (!strcmp(which,"input-foreign")) fixtureWindow=0xc48d;
    else if (!strcmp(which,"input-inactive")) state.record.active=false;
    else if (!strcmp(which,"input-stale")) fixtureNow+=nbt::kMediaStaleMs;
    else assert(false);
    assert(!fixtureDispatchInput(55) && fixtureNativeInputCalls==1 && fixtureNativeSourceActions==1);
    assert(!fixtureWindowShows && fixtureFrames.empty());
    fixtureStopDirect(); fixtureFinish();
    puts("PASS native input guard: priority/rear/foreign/inactive/stale passed unchanged to native controller");
}
static void fixtureInputPush() {
    fixtureInstallDirect(); fixtureInputModel(0,0,44); fixtureDirectRecord();
    assert(fixtureDispatchInput(56)); assert(state.inputPush && fixtureWindowShows==1);
    state.record.active=false; fixtureAppBytes[0x8e2]=1;
    assert(fixtureDispatchInput(56,false));
    assert(!state.inputPush && !fixtureNativeInputCalls && fixtureWindowShows==1);
    assert(!fixtureDispatchInput(56,false) && fixtureNativeInputCalls==1);
    fixtureAppBytes[0x8e2]=0; fixtureStopDirect(); fixtureFinish();
    puts("PASS captured push release: consumed once after source/priority change without reopening or native action");
}
static void fixtureInputBusy() {
    fixtureInstallDirect(); fixtureInputModel(0,0,44); fixtureDirectRecord();
    wake(); assert(fixturePump()); assert(!fixtureWindowShows && state.inputRecord.active);
    pthread_mutex_lock(&state.mutex);
    assert(fixtureDispatchInput(55)); fixtureInputFrame();
    pthread_mutex_unlock(&state.mutex);
    while (fixturePump()) {}
    const unsigned shows=fixtureWindowShows;
    fixtureNow+=nbt::kMediaStaleMs;
    pthread_mutex_lock(&state.mutex);
    assert(!fixtureDispatchInput(55) && fixtureNativeInputCalls==1 && fixtureWindowShows==shows);
    pthread_mutex_unlock(&state.mutex);
    fixtureStopDirect(); fixtureFinish();
    puts("PASS busy native input: fresh IC-owned cache paints once; expired cache passes through");
}
static void fixtureInputInstall(const char* which) {
    const bool missing=!strcmp(which,"input-missing-root");
    if (missing) fixtureRootAvailable=false;
    else if (!strcmp(which,"input-bad-controller")) *(uint32_t*)fixtureInputBytes=0x44556677;
    else if (!strcmp(which,"input-bad-lookup")) ++fixtureLookupMethod;
    else if (!strcmp(which,"input-bad-table")) ++fixtureInputVtable[1];
    else assert(false);
    fixtureInstallDirect(); assert(!state.inputInstalled); fixtureDirectRecord();
    wake(); assert(fixturePump());
    const unsigned updates=fixtureUpdates, frames=fixtureFrames.size();
    for (unsigned i=0;i!=5;++i) { wake(); assert(fixturePump()); }
    assert(fixtureUpdates==updates && fixtureFrames.size()==frames && !fixtureWindowShows);
    if (missing) {
        fixtureRootAvailable=true; wake(); assert(fixturePump());
        assert(state.inputInstalled && fixtureUpdates==updates+1 && fixtureFrames.size()==frames+3 && !fixtureWindowShows);
        const unsigned native=fixtureInputVtable[1];
        for (unsigned i=0;i!=12;++i) assert(state.inputVtable[i]==(i==5 ? (uint32_t)(uintptr_t)&inputHook : fixtureInputVtable[i]));
        assert(native==0x02ec3a68);
        *(uint32_t*)fixtureInputBytes=0x55667788; wake(); assert(fixturePump());
        assert(!state.inputInstalled && fixtureWord((uintptr_t)fixtureInputBytes)==0x55667788);
    }
    fixtureStopDirect();
    if (!strcmp(which,"input-bad-controller")) assert(fixtureWord((uintptr_t)fixtureInputBytes)==0x44556677);
    fixtureFinish(); puts("PASS native input install: fail closed, bounded retries, late root and foreign vtable ownership");
}
static void fixtureInputOwnerLoss() {
    fixtureInstallDirect(); fixtureInputModel(0,0,44); fixtureDirectRecord(); assert(fixtureDispatchInput(55));
    fixtureGlobalOwner=0; fixtureStopDirect();
    assert(fixtureWindowRestores==1 && fixtureWindow==fixtureFactoryWindow && !state.inputInstalled);
    assert(fixtureWord((uintptr_t)fixtureInputBytes)==0x02ec3a10);
    fixtureGlobalOwner=fixtureOwner; fixtureFinish();
    puts("PASS high-owner loss: stop still restores current native window and independent input vtable");
}
static void fixtureInputPushStop() {
    fixtureInstallDirect(); fixtureInputModel(0,0,44); fixtureDirectRecord(); assert(fixtureDispatchInput(56));
    state.stopping=1; wake(); assert(fixturePump());
    assert(!state.installed && state.inputInstalled && !state.stopped && !state.pending && state.inputPush);
    assert(fixtureWindowRestores==1 && fixtureWindowShows==1);
    assert(fixtureDispatchInput(56,false));
    for (unsigned n=0;fixturePump();++n) assert(n<8);
    assert(state.stopped && !state.inputInstalled && !state.inputPush && !fixtureNativeInputCalls);
    assert(fixtureWord((uintptr_t)fixtureInputBytes)==0x02ec3a10 && fixtureWindowShows==1);
    fixtureFinish(); puts("PASS Stop between push edges: paired release consumed through real vtable before unhook");
}
static void fixtureInputContextRecovery() {
    fixtureInstallDirect(); fixtureInputModel(0,0,44); fixtureDirectRecord();
    wake(); assert(fixturePump()); assert(!fixtureWindowShows);
    fixtureInputModel(0xc43d,2,44); fixtureAppBytes[0x8e2]=1;
    for (unsigned kind=1;kind!=4;++kind) dirty(fixtureProperty(kind),1);
    assert(fixtureHighUpdate()); while(fixturePump()) {}
    assert(!fixtureWindowShows && !state.frameActive);
    fixtureAppBytes[0x8e2]=0; fixtureInputModel(0xc49d,2,44);
    for (unsigned kind=1;kind!=4;++kind) dirty(fixtureProperty(kind),1);
    assert(fixtureHighUpdate()); assert(state.pending); // Native source publication, no AA key or title change.
    while(fixturePump()) {}
    assert(fixtureWindowShows==1 && !fixtureNativeInputCalls); fixtureInputFrame();
    const unsigned frames=fixtureFrames.size(), updates=fixtureUpdates;
    for (unsigned i=0;i!=5;++i) {
        fixtureNow+=100; state.record.updatedMs=fixtureNow;
        wake(); assert(fixturePump());
    }
    assert(fixtureWindowShows==1 && fixtureFrames.size()==frames && fixtureUpdates==updates);
    fixtureWindow=0; fixtureOwnerBytes[0x368]=0;
    for (unsigned i=0;i!=5;++i) { wake(); assert(fixturePump()); }
    assert(fixtureWindowShows==1 && fixtureFrames.size()==frames && fixtureUpdates==updates);
    assert(fixtureDispatchInput(55)); assert(fixtureWindowShows==2); fixtureInputFrame();
    fixtureStopDirect(); fixtureFinish();
    puts("PASS unchanged-track recovery: native CP publication reacquires once; heartbeat/closed popup never reopen");
}
struct FixtureReceiver {
        Publication view[3], pending[3];
        unsigned mask, generation, commits, consumed;
        FixtureReceiver() : mask(0), generation(0), commits(0), consumed(0) {}
        void receive() {
            while (consumed<fixtureFrames.size()) {
                const Publication& p=fixtureFrames[consumed++];
                if (p.mode!=1) continue;
                if (p.generation!=generation) { generation=p.generation; mask=0; }
                pending[p.kind-1]=p; mask|=1u<<(p.kind-1);
                if (mask==7) {
                    for (unsigned i=0;i!=3;++i) view[i]=pending[i];
                    ++commits; mask=0;
                }
            }
        }
};
static void fixtureClosedWithdraw() {
    FixtureReceiver receiver;
    fixtureInstallDirect(); fixtureInputModel(0,0,44); fixtureDirectRecord();
    assert(fixtureDispatchInput(55)); receiver.receive();
    assert(receiver.commits==1 && receiver.view[0].count==3 && receiver.view[1].count==3);
    assert(receiver.view[0].title==fixtureExpected("Трек") && receiver.view[2].artist==fixtureExpected("Автор"));
    const unsigned oldGeneration=receiver.view[0].generation, shows=fixtureWindowShows;
    fixtureCloseWindow(); dirty(fixtureProperty(1),1);
    assert(fixturePublish(fixtureProperty(1),0,0,1,0xffff)); receiver.receive();
    assert(receiver.commits==1 && receiver.view[2].artist==fixtureExpected("Автор"));
    fixtureNow+=100; state.record.updatedMs=fixtureNow; wake(); while(fixturePump()) {}
    assert(!state.frameActive && fixtureWindow==0 && fixtureWindowShows==shows);
    receiver.receive(); assert(receiver.commits==1);
    state.record.active=false; ++state.generation; wake(); while(fixturePump()) {}
    receiver.receive();
    assert(receiver.commits==2 && receiver.view[0].generation!=oldGeneration);
    assert(receiver.view[0].generation==receiver.view[1].generation && receiver.view[1].generation==receiver.view[2].generation);
    assert(receiver.view[0].count==0 && receiver.view[1].count==2 && receiver.view[1].focus==0);
    assert(receiver.view[0].title==fixtureExpected("") && receiver.view[2].artist==fixtureExpected(""));
    assert(!receiver.view[0].shadow && !receiver.view[1].shadow && !receiver.view[2].shadow);
    const unsigned frames=fixtureFrames.size(), updates=fixtureUpdates;
    for (unsigned i=0;i!=3;++i) { wake(); assert(fixturePump()); }
    assert(fixtureFrames.size()==frames && fixtureUpdates==updates && fixtureWindow==0 && fixtureWindowShows==shows);
    fixtureStopDirect(); fixtureFinish();
    puts("PASS closed native withdrawal: complete receiver triplet clears AAD header/content without opening popup or repeated inactive publication");
}
static void fixtureClosedPublished(FixtureReceiver& receiver) {
    fixtureInstallDirect(); fixtureInputModel(0,0,44); fixtureDirectRecord();
    assert(fixtureDispatchInput(55)); receiver.receive();
    assert(receiver.commits==1 && receiver.view[0].title==fixtureExpected("Трек"));
    fixtureCloseWindow(); fixtureNow+=100; state.record.updatedMs=fixtureNow;
    wake(); while(fixturePump()) {}
    assert(!state.frameActive && state.publishedOwner==fixtureOwner && fixtureWindow==0);
    state.record.active=false; ++state.generation;
}
static void fixtureAssertNativeEmpty(const FixtureReceiver& receiver) {
    assert(receiver.commits>=2 && receiver.view[0].count==0 && receiver.view[1].count==2);
    assert(receiver.view[0].title==fixtureExpected("") && receiver.view[2].artist==fixtureExpected(""));
    assert(receiver.view[0].generation==receiver.view[1].generation &&
           receiver.view[1].generation==receiver.view[2].generation);
    for (unsigned i=0;i!=3;++i) assert(!receiver.view[i].shadow);
}
static void fixtureFactoryCloseBeforeWithdraw() {
    FixtureReceiver receiver; fixtureInstallDirect(); fixtureInputModel(0,0,44); fixtureDirectRecord();
    assert(fixtureDispatchInput(55)); receiver.receive(); assert(receiver.commits==1);
    const unsigned shows=fixtureWindowShows;
    fixtureCloseWindow(); dirty(fixtureProperty(1),1); assert(fixtureHighUpdate());
    receiver.receive(); fixtureAssertNativeEmpty(receiver);
    assert(receiver.commits==2 && state.publishedOwner==fixtureOwner);
    const unsigned closedGeneration=receiver.view[0].generation;
    fixtureNow+=100; state.record.updatedMs=fixtureNow; wake(); while(fixturePump()) {}
    assert(!state.frameActive && state.publishedOwner==fixtureOwner && fixtureWindow==0 && fixtureWindowShows==shows);
    state.record.active=false; ++state.generation; wake(); while(fixturePump()) {}
    receiver.receive(); fixtureAssertNativeEmpty(receiver);
    assert(receiver.commits==3 && receiver.view[0].generation!=closedGeneration && !state.publishedOwner);
    const unsigned frames=fixtureFrames.size(), updates=fixtureUpdates;
    for (unsigned i=0;i!=3;++i) { wake(); assert(fixturePump()); }
    assert(fixtureFrames.size()==frames && fixtureUpdates==updates && fixtureWindow==0 && fixtureWindowShows==shows);
    fixtureStopDirect(); fixtureFinish();
    puts("PASS native popup closure: empty factory triplet retains the AA lease until a fresh explicit source withdrawal");
}
static void fixtureWithdrawGuard(const char* which) {
    FixtureReceiver receiver; fixtureClosedPublished(receiver);
    const bool empty=!strcmp(which,"withdraw-empty"), mismatch=!strcmp(which,"withdraw-mismatch");
    const bool owner=!strcmp(which,"withdraw-owner"), priority=!strcmp(which,"withdraw-priority");
    if (empty) fixtureSubCount[1]=0;
    else if (mismatch) ++fixtureSubs[1][1];
    else if (owner) fixtureGlobalOwner=0;
    else if (priority) fixtureAppBytes[0x8e2]=1;
    else if (!strcmp(which,"withdraw-foreign")) fixtureWindow=0xc48d;
    else assert(false);
    const unsigned frames=fixtureFrames.size(), updates=fixtureUpdates, shows=fixtureWindowShows;
    for (unsigned i=0;i!=4;++i) {
        wake(); for (unsigned n=0;fixturePump();++n) assert(n<4);
    }
    assert(fixtureFrames.size()==frames && fixtureUpdates==updates && fixtureWindowShows==shows && !state.pending);
    if (empty || mismatch) {
        assert(state.publishedOwner==fixtureOwner);
        fixtureSubCount[1]=2; fixtureSubs[1][1]=fixtureSubs[0][1];
        assert(publishHook(fixtureProperty(1),0,0,0,0x2244) && state.pending);
        for (unsigned n=0;fixturePump();++n) assert(n<4);
        receiver.receive(); fixtureAssertNativeEmpty(receiver); assert(!state.publishedOwner);
    }
    fixtureStopDirect(); fixtureGlobalOwner=fixtureOwner; fixtureFinish();
    puts("PASS withdrawal guard: unsafe owner/priority/cohort never publishes; restored cohort and native Get retry the retained lease");
}
static void fixtureWithdrawFreshNative(bool priority) {
    FixtureReceiver receiver; fixtureClosedPublished(receiver);
    if (priority) { fixtureFactoryWindow=0xc35f; fixtureAppBytes[0x8e2]=1; }
    fixtureRestoreWindow(fixtureApp,false); receiver.receive();
    assert(receiver.view[0].count==2 && receiver.view[0].title==fixtureExpected("Current native title"));
    const unsigned frames=fixtureFrames.size(), shows=fixtureWindowShows;
    fixtureCloseWindow(); // The fresh native frame can outlive its own popup too.
    for (unsigned i=0;i!=3;++i) { wake(); for (unsigned n=0;fixturePump();++n) assert(n<4); }
    receiver.receive();
    assert(fixtureFrames.size()==frames && fixtureWindowShows==shows && fixtureWindow==0);
    assert(receiver.view[0].count==2 && receiver.view[0].title==fixtureExpected("Current native title"));
    fixtureStopDirect(); fixtureFinish();
    puts("PASS newer native frame: withdrawal never erases the current CarPlay/priority receiver cache after its popup closes");
}
static void fixtureWithdrawFailure(unsigned kind) {
    FixtureReceiver receiver; fixtureClosedPublished(receiver);
    fixtureNativeFailure=true; fixtureSerializeFailure=true; fixtureFailKind=kind; fixtureFailRemaining=1;
    const unsigned calls=fixtureCalls.size();
    wake(); assert(fixturePump());
    assert(fixtureFailRemaining==0 && state.publishedOwner==fixtureOwner);
    unsigned attempted=0;
    for (unsigned i=calls;i!=fixtureCalls.size();++i)
        if (!fixtureCalls[i].shadow && fixtureCalls[i].mode==1) attempted|=1u<<(fixtureCalls[i].kind-1);
    assert(attempted==7); // A failed Content/Position send must not short-circuit the other native properties.
    for (unsigned i=0;state.publishedOwner && i!=4;++i) { wake(); assert(fixturePump()); }
    assert(!state.publishedOwner);
    receiver.receive(); fixtureAssertNativeEmpty(receiver);
    const unsigned frames=fixtureFrames.size(), updates=fixtureUpdates;
    for (unsigned i=0;i!=3;++i) { wake(); assert(fixturePump()); }
    assert(fixtureFrames.size()==frames && fixtureUpdates==updates && !state.pending);
    fixtureStopDirect(); fixtureFinish();
    puts("PASS native withdrawal failure: every sender is checked, lease survives a false return, retry commits a complete native triplet once");
}
static void fixtureWithdrawBoundedFailure() {
    FixtureReceiver receiver; fixtureClosedPublished(receiver);
    fixtureNativeFailure=true; fixtureSerializeFailure=true; fixtureFailKind=1; fixtureFailRemaining=100;
    wake(); unsigned attempts=0;
    while (fixturePump()) assert(++attempts<5);
    assert(state.publishedOwner==fixtureOwner && !state.pending);
    const unsigned frames=fixtureFrames.size(), updates=fixtureUpdates;
    for (unsigned i=0;i!=3;++i) { wake(); assert(fixturePump()); }
    assert(fixtureFrames.size()==frames && fixtureUpdates==updates && !state.pending);
    fixtureNativeFailure=false; fixtureFailRemaining=0;
    assert(publishHook(fixtureProperty(1),0,0,0,0x2244) && state.pending);
    for (unsigned n=0;fixturePump();++n) assert(n<4);
    receiver.receive(); fixtureAssertNativeEmpty(receiver); assert(!state.publishedOwner);
    fixtureStopDirect(); fixtureFinish();
    puts("PASS bounded native withdrawal retries: persistent failure stays quiet, a later native Get retries the pending lease");
}
static void fixtureWithdrawPendingRecovery() {
    FixtureReceiver receiver; fixtureInstallDirect(); fixtureDirectRecord();
    wake(); assert(fixturePump()); receiver.receive();
    assert(state.frameActive && !state.ownsInputWindow && receiver.commits==1);
    fixtureFailKind=2; fixtureFailRemaining=1; fixtureSerializeFailure=true;
    state.record.cursor=nbt::kNativeMediaCursorPrev; state.record.cursorMs=fixtureNow; ++state.generation;
    wake(); assert(fixturePump());
    assert(state.recovering && state.pending && state.publishedOwner==fixtureOwner && !state.ownsInputWindow);
    state.record.active=false; ++state.generation;
    for (unsigned n=0;fixturePump();++n) assert(n<4);
    receiver.receive();
    assert(!state.recovering && !state.pending && !state.frameActive && !state.publishedOwner);
    assert(receiver.view[0].title==fixtureExpected("Factory title") &&
           receiver.view[2].artist==fixtureExpected("Factory device"));
    assert(!receiver.view[0].shadow && !receiver.view[1].shadow && !receiver.view[2].shadow);
    assert(receiver.view[0].generation==receiver.view[1].generation &&
           receiver.view[1].generation==receiver.view[2].generation && !fixtureWindowRestores);
    const unsigned updates=fixtureUpdates, frames=fixtureFrames.size();
    for (unsigned i=0;i!=3;++i) { wake(); assert(fixturePump()); }
    assert(fixtureUpdates==updates && fixtureFrames.size()==frames && !state.pending);
    fixtureStopDirect(); fixtureFinish();
    puts("PASS inactive before queued repair: native withdrawal clears the lease and cancels recovery without a retry loop");
}
static void fixtureWithdrawStop(bool persistent) {
    FixtureReceiver receiver; fixtureClosedPublished(receiver);
    fixtureNativeFailure=true; fixtureSerializeFailure=true; fixtureFailKind=1;
    fixtureFailRemaining=persistent ? 100 : 1;
    const unsigned updates=fixtureUpdates;
    state.stopping=1; wake(); assert(fixturePump());
    assert(state.installed && state.publishedOwner==fixtureOwner && state.withdrawAttempts==1 && state.pending && !state.stopped);
    assert(fixturePump()); receiver.receive();
    assert(!state.installed && !state.inputInstalled && state.stopped && !state.pending && fixtureUpdates==updates+2);
    if (persistent) {
        assert(receiver.commits==1 && receiver.view[0].title==fixtureExpected("Трек"));
    } else {
        fixtureAssertNativeEmpty(receiver); assert(!state.publishedOwner);
    }
    for (unsigned i=0;i!=3;++i) { wake(); assert(fixturePump()); }
    assert(fixtureUpdates==updates+2 && !state.pending && fixtureWord((uintptr_t)fixtureProperty(1))==0x02ec0178);
    fixtureFinish();
    puts("PASS plugin Stop withdrawal: one retry runs before unhook; persistent send failure cannot keep shutdown pending");
}
static void fixtureLifecycle() {
    fixtureSetInput(true);
    assert(start(0)); assert(start(0)); fixtureWait(true);
    assert(state.installed && state.saved && fixturePins == 1 && fixtureUpdates && fixturePublishes);
    stop();
    assert(!state.running && !state.installed && !state.pending && state.stopped && !state.saved);
    assert(fixtureText(0,"Factory title") && fixtureText(1,"Factory artist"));
    assert(fixtureWord((uintptr_t)fixtureOwner + 0x33c)==0x02ec0178);
    assert(fixtureWord((uintptr_t)fixtureOwner + 0x2ec)==0x02ec0068);
    assert(fixtureWord((uintptr_t)fixtureOwner + 0x374)==0x02ec0028);
    assert(fixtureStrings.size()==4); // Only two native rows and two Info strings retain references.
    stop(); // Idempotent.

    assert(start(0)); fixtureWait(true);
    fixtureFactoryRow(0,"OEM replacement");
    stop();
    assert(fixtureText(0,"OEM replacement") && fixtureText(1,"Factory artist"));
    assert(fixtureStrings.size()==4);

    assert(start(0)); fixtureWait(true);
    fixtureFactoryRow(1,"OEM artist");
    // Another update recaches only the changed factory row, not our title as an original.
    fixtureCurrent=fixtureIC; assert(setTexts(fixtureOwner,&fixtureInput)); fixtureCurrent=fixtureApp;
    stop();
    assert(fixtureText(0,"OEM replacement") && fixtureText(1,"OEM artist"));
    assert(fixtureStrings.size()==4);

    assert(start(0)); fixtureWait(true);
    fixturePumpEnabled=false; wake(); stop();
    assert(!state.running && state.stopping && !state.stopped && state.pending);
    assert(!start(0)); // A queued old cleanup must finish before a new lifecycle starts.
    fixturePumpEnabled=true; while(fixturePump()) {}
    assert(state.stopped && !state.installed && !state.pending);
    assert(fixtureWord((uintptr_t)fixtureOwner+0x33c)==0x02ec0178 &&
           fixtureWord((uintptr_t)fixtureOwner+0x2ec)==0x02ec0068 &&
           fixtureWord((uintptr_t)fixtureOwner+0x374)==0x02ec0028);
    fixtureSetInput(false);
    assert(start(0));
    for(unsigned i=0;i!=30;++i) { fixturePump(); usleep(1000); }
    assert(fixtureText(0,"OEM replacement") && fixtureText(1,"OEM artist"));
    stop(); assert(fixtureStrings.size()==4 && fixturePins==1);
    fixtureFinish();
    puts("PASS actual hook lifecycle: install, stop/unhook, restart, queued cleanup and per-row restore");
}
int main(int argc, char** argv) {
    fixtureWindow=argc>2 ? 0xc491 : 0xc495;
    fixtureInit(); const char* test=argc>1 ? argv[1] : "lifecycle";
    if (!strcmp(test,"native-context")) fixtureNativeContext();
    else if (!strcmp(test,"input-carplay") || !strcmp(test,"input-radio") || !strcmp(test,"input-active")) fixtureInputTakeover(test);
    else if (!strncmp(test,"input-priority",14) || !strcmp(test,"input-rear") || !strcmp(test,"input-foreign") ||
             !strcmp(test,"input-inactive") || !strcmp(test,"input-stale")) fixtureInputGuard(test);
    else if (!strcmp(test,"input-push")) fixtureInputPush();
    else if (!strcmp(test,"input-busy")) fixtureInputBusy();
    else if (!strcmp(test,"input-missing-root") || !strcmp(test,"input-bad-controller") ||
             !strcmp(test,"input-bad-lookup") || !strcmp(test,"input-bad-table")) fixtureInputInstall(test);
    else if (!strcmp(test,"input-owner-loss")) fixtureInputOwnerLoss();
    else if (!strcmp(test,"input-push-stop")) fixtureInputPushStop();
    else if (!strcmp(test,"input-context-recovery")) fixtureInputContextRecovery();
    else if (!strcmp(test,"closed-withdraw")) fixtureClosedWithdraw();
    else if (!strcmp(test,"factory-close-withdraw")) fixtureFactoryCloseBeforeWithdraw();
    else if (!strcmp(test,"withdraw-empty") || !strcmp(test,"withdraw-mismatch") || !strcmp(test,"withdraw-foreign") ||
             !strcmp(test,"withdraw-owner") || !strcmp(test,"withdraw-priority")) fixtureWithdrawGuard(test);
    else if (!strcmp(test,"withdraw-new-cp") || !strcmp(test,"withdraw-new-priority")) fixtureWithdrawFreshNative(!strcmp(test,"withdraw-new-priority"));
    else if (!strncmp(test,"withdraw-failure",16)) fixtureWithdrawFailure((unsigned)(test[16]-'0'));
    else if (!strcmp(test,"withdraw-bounded")) fixtureWithdrawBoundedFailure();
    else if (!strcmp(test,"withdraw-pending-recovery")) fixtureWithdrawPendingRecovery();
    else if (!strcmp(test,"withdraw-stop-once") || !strcmp(test,"withdraw-stop-persistent")) fixtureWithdrawStop(!strcmp(test,"withdraw-stop-persistent"));
    else if (!strcmp(test,"lifecycle")) fixtureLifecycle();
    else if (!strcmp(test,"unknown-version") || !strcmp(test,"unknown-hash") || !strcmp(test,"unbound-process")) fixtureUnsupportedProfile(test);
    else if (!strcmp(test,"diagnostic")) fixtureDiagnosticCheck();
    else if (!strcmp(test,"cancel-fingerprint")) fixtureCancelFingerprint();
    else if (!strcmp(test,"reader-next")) fixtureReaderRefresh(true);
    else if (!strcmp(test,"reader-none")) fixtureReaderRefresh(false);
    else if (!strcmp(test,"reader-incomplete")) fixtureIncompleteReader(false);
    else if (!strcmp(test,"reader-incomplete-clear")) fixtureIncompleteReader(true);
    else if (!strcmp(test,"transaction")) fixtureTransaction();
    else if (!strcmp(test,"get")) fixtureGet();
    else if (!strcmp(test,"subscription")) fixturePositionSubscription();
    else if (!strcmp(test,"empty")) fixtureSubscribers(false);
    else if (!strcmp(test,"mismatch")) fixtureSubscribers(true);
    else if (!strcmp(test,"cohort-recovery")) fixtureCohortRecovery();
    else if (!strcmp(test,"cursor")) fixtureCursor();
    else if (!strcmp(test,"pause") || !strcmp(test,"stale") || !strcmp(test,"cursor-retained")) fixtureLifetime(test);
    else if (!strcmp(test,"unhook-content")) fixtureUnhook(1);
    else if (!strcmp(test,"unhook-position")) fixtureUnhook(2);
    else if (!strcmp(test,"unhook-info")) fixtureUnhook(3);
    else if (!strcmp(test,"snapshot")) fixtureSnapshotFailure();
    else if (!strcmp(test,"owner")) fixtureOwnerMismatch();
    else if (!strncmp(test,"recovery-",9)) fixtureRecoveryContext(test);
    else if (!strncmp(test,"failure",7)) fixtureFailure((unsigned)(test[7]-'0'),strchr(test+8,'t')!=0,strchr(test+8,'s')!=0);
    else assert(false);
}
'''

compiler = shutil.which("g++") or shutil.which("clang++")
assert compiler, "A POSIX C++ compiler is required"
with tempfile.TemporaryDirectory(prefix="native-hook-lifecycle-") as temp:
    cpp, exe = Path(temp) / "lifecycle.cpp", Path(temp) / "lifecycle"
    cpp.write_text(prefix + source + suffix)
    subprocess.run([compiler, "-std=c++98", "-Wall", "-pthread", "-I" + str(ROOT / "src"),
                    "-I" + str(ROOT / "include"), "-I" + str(ROOT / "rhmiapp"), str(cpp), "-o", str(exe)], check=True)
    cases = ["native-context","unknown-version","unknown-hash","unbound-process","diagnostic","cancel-fingerprint","lifecycle", "reader-next", "reader-none", "reader-incomplete", "reader-incomplete-clear", "transaction", "get", "subscription", "empty", "mismatch", "cursor", "pause", "stale",
             "cursor-retained", "unhook-content", "unhook-position", "unhook-info", "snapshot", "owner"]
    cases += ["recovery-context", "recovery-context-stop", "recovery-owner", "cohort-recovery", "closed-withdraw", "factory-close-withdraw"]
    cases += ["withdraw-empty","withdraw-mismatch","withdraw-owner","withdraw-priority","withdraw-foreign",
              "withdraw-new-cp","withdraw-new-priority","withdraw-bounded"]
    cases += ["withdraw-pending-recovery","withdraw-stop-once","withdraw-stop-persistent"]
    cases += ["withdraw-failure"+str(i) for i in (1,2,3)]
    cases += ["input-carplay","input-radio","input-active","input-push","input-push-stop","input-context-recovery","input-busy","input-owner-loss",
              "input-rear","input-foreign","input-inactive","input-stale",
              "input-missing-root","input-bad-controller","input-bad-lookup","input-bad-table"]
    cases += ["input-priority"+str(i) for i in range(4)]
    cases += [f"failure{stage}{where}" for stage in (1, 2, 3) for where in ("", "t")]
    cases += [f"failure{stage}{where}s" for stage in (1, 2, 3) for where in ("", "t")]
    failures = []
    for window in ([], ["external-media"]):
        for case in cases:
            print(f"Testing {case} in {'C491' if window else 'C495'}", flush=True)
            result = subprocess.run([str(exe), case, *window], timeout=10)
            if result.returncode:
                failures.append((case, "C491" if window else "C495", result.returncode))
    assert not failures, failures
