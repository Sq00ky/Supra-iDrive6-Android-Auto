// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// Key hook, the part that runs inside HmiMain3D: the swapped pointer, the hook function and its once-a-second tick. The
// decisions are in key_hook.hpp (host-tested). Shared by the iDrive app (nbt_aad_app.cpp) and the IDEmu bench library
// (key_hook_bench.cpp), so the bench runs exactly this code.
//
// The includer provides, before including: alog(fmt, ...), nowMs(), fileExists(path), and nbt::dataFile /
// nbt::makeDataDir (src/nbt_paths.hpp); plus <dlfcn.h>, <fcntl.h>, <unistd.h>, <string.h> and RTLD_DEFAULT. It also
// defines nbtKeyHookAnchor (exported) at file scope (outside any namespace): pinLibrary() finds our own library by it.
#ifndef NBT_AAD_KEY_HOOK_IDRIVE_HPP
#define NBT_AAD_KEY_HOOK_IDRIVE_HPP

#include "key_hook.hpp"
#include "../src/car/key_owner.hpp"
#include "elf_got.hpp"
#include "dsi_hook.hpp"   // the includer also includes these at file scope (it includes this file inside a namespace)

// ---- key hook (key_hook.hpp) -----------------------------------------------------------------------------------------
// One swapped word while nbt-aad asks for it: the DSI client's GOT entry (khDsiHook: sees every MOST message before iDrive,
// drops Android Auto's key presses). Everything that decides lives in key_hook.hpp and key_owner.hpp (host-tested); this
// part touches iDrive's memory and is kept as small as possible.
namespace keyhookimpl {

// The one iDrive build this was tested on (NBTevo_Y24073J HmiMain3D, md5 cb648f29a7ee67fa0b44e745011da7b8), known by where
// two of its exported symbols are. HmiMain3D is a fixed-address executable, so these are its runtime addresses too. They are
// only compared, never used.
const uintptr_t kTestedVtable    = 0x039ba120;   // _ZTVN24CPxyCentralControlSystem14CccsPushButtonE
const uintptr_t kTestedReadUByte = 0x0025b200;   // _Z9readUByteP10IHmiStreamRh

#ifndef NBT_KEYHOOK_FILES
#define NBT_KEYHOOK_FILES "keyhook"        // the IDEmu bench has its own: it runs next to the real app, with the same data dir
#endif
const char* const kMarkerName = NBT_KEYHOOK_FILES "-armed";   // data dir: on flash while the hook is in
const char* const kOffName    = NBT_KEYHOOK_FILES "-off";     // data dir: the hook stays out until deleted by hand

// Shared with khDsiHook (iDrive's MOST thread). Word-sized and written whole; the heartbeat goes last.
volatile uint32_t g_heartbeatMs = 0;       // nowMs() of the last tick that refreshed the inputs; 0 = never
volatile int g_ownFd = -1;                 // nbt-aad's ownership record (key_owner.hpp), opened by the tick, never closed
volatile int g_block = 0;                  // mode 2: drop; 0 = only log what would be dropped
void (*g_onOptionKey)() = NULL;            // called on iDrive's MOST thread when OPTION should open our Settings page
nbt::keyhook::Tracker g_tracker;           // MOST client thread only (khDsiHook)
nbt::keyhook::Turns g_turns;               // the same; the tick reads shift()
nbt::keyhook::State35 g_state35;            // the newer controller; threads as above

bool g_untested = false;                   // the hook is in on a firmware it was never tested on
bool g_pretendUntested = false;            // bench only: treat the tested build as unknown
nbt::keyhook::MarkerRule g_markerRule;
bool g_markerOn = false;
bool g_armed = false;
bool g_leaving = false;                    // to be taken out once iDrive's knob position starts afresh (tick)
uint32_t g_armedMs = 0;
uint32_t g_workingMs = 0;                  // since when it has worked without a break (MarkerRule): not while g_leaving
volatile int g_restartWanted = 0;          // tick -> MOST thread: have iDrive restart the knob position (TurnCopy)
volatile int g_restartSent = 0;            // MOST thread -> tick: done, to be logged
const volatile int* g_blankPage = NULL;    // not 0 while iDrive's focus is on our blank page; written in its focus callback
volatile uint32_t g_caughtUp = 0;          // times iDrive was given the real position there

// The heartbeat counts for key_owner.hpp's kFreshMs (2.5 s): the poll runs once a second, ticks up to 1.3 s were seen (car
// 2026-12-16). nbt-aad applies the same limit to the same value (heartbeatMs(), sent with "keyhook N").

// ---- DSI layer (dsi_hook.hpp): one GOT word in libsys_dsi_base ------------------------------------------------------
// khDsiHook reads iDrive's MOST messages first and calls the real DSIClientDataResponse, except for a key press that is
// Android Auto's (the newer controller's messages are changed instead, key_hook.hpp State35). Leaving the call out is safe:
// DSIClientRun has already answered the sender, and the function itself returns early without touching the stream when the
// client has no data callback.
typedef void (*DsiFn)(void* client, void* stream);

// libsys_dsi_base.gpp.so.4 (sha256 6a25bdb9..., the same file in 007_001_016, 007_030_001, 007_039_008, 007_051_002 and
// NBTFoundry's Y21432J): where elf_got.hpp finds things in the tested one, as offsets from its load address.
const uintptr_t kDsiFnOff     = 0x3d20;    // DSIClientDataResponse
const uintptr_t kDsiGotOff    = 0x9ff8;    // its GOT slot (called by DSIClientRun 0x47cc)
// iDrive's DSYSMOSTServer client is known by its data callback. That has no name to look up, so it is learned at every
// install, on every build: the callback of the client that gets the first controller message (which is handled already).
// kMostDispatch: what it is on the tested build (set by FUN_02b78688). Only compared in the log, never used.
const uintptr_t kMostDispatch = 0x02b787d0;
volatile uintptr_t g_mostCb = 0;           // 0 = not learned yet
bool g_mostCbLogged = false;               // tick only
const int kClientDataCbOff    = 0xd4;
const int32_t kDsiMaxBound    = 1 << 20;   // a sanity limit on the stream's size, not a DSI rule

DsiFn g_dsiReal = NULL;                    // set once, never cleared
void** g_dsiSlot = NULL;
bool g_dsiArmed = false;
bool g_dsiRefused = false;                 // resolveDsi said no: not tried again in this app's life
volatile uint32_t g_dsiAll = 0, g_dsiParsed = 0, g_dsiInsane = 0;   // MOST thread only writes (one DSIClientRun thread)
volatile uint32_t g_dsiRawLeft = 0;                                 // set before the slot is written
nbt::keyhook::Ring<64, nbt::dsihook::Record> g_dsiRing;
nbt::dsihook::TurnCopy g_turnCopy(false), g_turnCopy35(true);   // MOST thread only
unsigned g_dsiFailLogged = 0, g_dsiInputs = 0, g_dsiKept = 0;

// Whose press is it, right now. Reading nbt-aad's record costs one small read from RAM per controller key message.
nbt::keyhook::Inputs ownerNow(uint32_t* flags) {
    nbt::keyhook::Inputs in = { false, 0 };
    *flags = 0;
    const uint32_t hb = g_heartbeatMs;
    const int fd = g_ownFd;
    if (!hb || (int32_t)(nowMs() - hb) >= (int32_t)nbt::keyown::kFreshMs || fd < 0) return in;
    nbt::keyown::Rec rec;
    const int err = errno;                               // iDrive's thread: leave its errno alone
    const ssize_t got = pread(fd, &rec, sizeof(rec), 0);
    errno = err;
    nbt::keyown::Owner o;
    if (!nbt::keyown::unpack(rec, (int32_t)got, nowMs(), &o)) return in;
    in.fresh = true;
    in.ownMask = o.mask;
    *flags = o.flags;
    return in;
}

// Before the MOST client is known: is this a controller message (E5) with everything where it should be?
bool fromController(void* stream) {
    const uint32_t* w = (const uint32_t*)stream;
    nbt::dsihook::View v;
    v.buf = (const uint8_t*)(uintptr_t)w[4];
    v.bound = (int32_t)w[0];
    v.pos = (int32_t)w[3];
    if (w[5] != 0 || !nbt::dsihook::sane(v, kDsiMaxBound)) return false;
    nbt::dsihook::Msg m;
    return nbt::dsihook::parse(v, &m) == nbt::dsihook::kOk && nbt::dsihook::isControllerStatus(m);
}

// A message of our own for iDrive: right after a real one, on the same thread and with the same stream object, which gets
// its own buffer back afterwards.
void sendOwn(void* client, void* stream, const nbt::dsihook::View& v) {
    uint32_t* w = (uint32_t*)stream;
    const uint32_t bound = w[0], pos = w[3], buf = w[4], err = w[5];
    w[0] = (uint32_t)v.bound; w[3] = (uint32_t)v.pos; w[4] = (uint32_t)(uintptr_t)v.buf; w[5] = 0;
    g_dsiReal(client, stream);
    w[0] = bound; w[3] = pos; w[4] = buf; w[5] = err;
}

// Turns were kept from iDrive. On our blank page it can have them all at once: nothing moves there, and nothing is left to
// correct later. Otherwise, when the hook wants to come out: have iDrive restart the position (older controller only).
void settleTurns(void* client, void* stream) {
    nbt::dsihook::View v;
    if (g_blankPage && *g_blankPage) {
        if (g_turns.shift() && g_turnCopy.turn(g_turns.realPos(), &v)) {
            sendOwn(client, stream, v);
            g_turns.caughtUp();
            g_caughtUp = g_caughtUp + 1;
        }
        if (g_state35.shift() && g_turnCopy35.turn(g_state35.realPos(), &v)) {
            sendOwn(client, stream, v);
            g_state35.caughtUp();
            g_caughtUp = g_caughtUp + 1;
        }
    }
    if (g_restartWanted) {
        g_restartWanted = 0;
        if (!g_turns.shift() || !g_turnCopy.invalid(g_turns.idrivePos(), &v)) return;
        sendOwn(client, stream, v);
        g_restartSent = 1;
    }
}

extern "C" void khDsiHook(void* client, void* stream) {
    bool drop = false;
    const uintptr_t cb = client ? *(const uintptr_t*)((const char*)client + kClientDataCbOff) : 0;
    const uintptr_t most = g_mostCb;
    if (cb && stream && (cb == most || (!most && fromController(stream)))) {
        if (!most) g_mostCb = cb;
        ++g_dsiAll;
        const uint32_t* w = (const uint32_t*)stream;
        nbt::dsihook::View v;
        v.buf = (const uint8_t*)(uintptr_t)w[4];
        v.bound = (int32_t)w[0];
        v.pos = (int32_t)w[3];
        if (w[5] == 0 && nbt::dsihook::sane(v, kDsiMaxBound)) {
            nbt::dsihook::Msg m;
            const int res = nbt::dsihook::parse(v, &m);
            if (res == nbt::dsihook::kOk) ++g_dsiParsed;
            const bool input = res == nbt::dsihook::kOk && nbt::dsihook::isInput(m);
            const bool failed = res == nbt::dsihook::kShort || res == nbt::dsihook::kNoHeader;
            bool raw = false;
            if (g_dsiRawLeft) { --g_dsiRawLeft; raw = true; }
            int verdict = -1;
            if (res == nbt::dsihook::kOk && nbt::dsihook::isC20(m)) {
                uint32_t flags = 0;
                const nbt::keyhook::Inputs in = ownerNow(&flags);
                verdict = g_tracker.decide(m.data, in);
                drop = g_block && nbt::keyhook::blocks(verdict);
                if (drop && verdict == nbt::keyhook::kBlock && (flags & nbt::keyown::kOptionOpensSettings) &&
                    nbt::keyhook::hardKeySlot(m.data) == nbt::keyown::kOption && g_onOptionKey) g_onOptionKey();
            }
            uint16_t pos = 0;
            int shift = 0;
            const bool turn = res == nbt::dsihook::kOk && nbt::dsihook::isC10(m);
            if (turn) {
                g_turnCopy.keep(v, m);
                uint32_t flags = 0;
                verdict = g_turns.decide(m.data, ownerNow(&flags), g_block != 0, &pos);
                drop = g_block && nbt::keyhook::blocks(verdict);
                if (!drop) shift = (int16_t)(uint16_t)((m.data[3] << 8 | m.data[4]) - pos);
            } else if (res == nbt::dsihook::kOk && nbt::dsihook::isC30(m)) {
                g_turns.restarted();
            }
            // The newer controller (CCS35up; never tested on a car): always passed on, with Android Auto's part taken out.
            uint8_t copy[8];
            unsigned copyLen = 0;
            nbt::keyhook::Change35 c35;
            const bool knob35 = res == nbt::dsihook::kOk && nbt::dsihook::isC46(m);
            if (knob35 || (res == nbt::dsihook::kOk && nbt::dsihook::isKeys35(m))) {
                uint32_t flags = 0;
                const nbt::keyhook::Inputs in = ownerNow(&flags);
                copyLen = knob35 ? nbt::keyhook::kC46Len : nbt::keyhook::kKeys35Len;
                if (knob35) g_state35.knob(m.data, in, g_block != 0, copy, &c35);
                else g_state35.keys(m.data, in, g_block != 0, copy, &c35);
                if (g_block && (c35.downKept & (1u << nbt::keyown::kOption)) && (flags & nbt::keyown::kOptionOpensSettings) &&
                    g_onOptionKey) g_onOptionKey();
            }
            const bool edit35 = copyLen && memcmp(copy, m.data, copyLen) != 0;
            if (raw || input || failed) {
                uint32_t idx;
                nbt::dsihook::Record* r = g_dsiRing.claim(&idx);
                r->ms = nowMs();
                nbt::dsihook::fill(r, v, m, res, raw);
                r->verdict = (int8_t)verdict;
                r->dropped = drop ? 1 : 0;
                r->shift = (int16_t)shift;
                if (copyLen) {
                    r->ccs35 = 1;
                    r->edited = edit35 ? 1 : 0;
                    r->verdict = c35.press;
                    r->turn = c35.turn;
                    r->shift = c35.shift;
                    r->downKept = c35.downKept; r->downPassed = c35.downPassed;
                    r->upKept = c35.upKept; r->upPassed = c35.upPassed;
                }
                g_dsiRing.publish(r, idx);
            }
            if (shift) {                                 // iDrive's own copy of the message, which it reads right after this
                uint8_t* d = const_cast<uint8_t*>(m.data);
                d[3] = (uint8_t)(pos >> 8);
                d[4] = (uint8_t)pos;
            }
            if (edit35) memcpy(const_cast<uint8_t*>(m.data), copy, copyLen);   // the same for the newer controller
            if (knob35) g_turnCopy35.keep(v, m);         // after the change: push and tilt as iDrive knows them
        } else {
            ++g_dsiInsane;
        }
    }
    if (!drop) g_dsiReal(client, stream);
    if (cb && stream && cb == g_mostCb) settleTurns(client, stream);
}

// DSIClientDataResponse and the word DSIClientRun calls it through. False for a library the hook cannot go into (logged
// once, not tried again) or while that word still holds the lazy resolver. g_dsiTested: the library it was tested with.
bool g_dsiTested = false;
bool resolveDsi() {
    if (g_dsiRefused) return false;
    if (g_dsiSlot) return true;
    void* fn = dlsym(RTLD_DEFAULT, "DSIClientDataResponse");
    Dl_info i;
    memset(&i, 0, sizeof(i));
    if (!fn || !dladdr(fn, &i) || !i.dli_fbase) {
        g_dsiRefused = true;
        alog("key hook DSI: DSIClientDataResponse not found (%p): never installed", fn);
        return false;
    }
    const uintptr_t base = (uintptr_t)i.dli_fbase;
    const char* name = i.dli_fname ? i.dli_fname : "";
    const uint32_t off = nbt::elfgot::Image((const uint8_t*)base, (uint32_t)base).jumpSlot("DSIClientDataResponse");
    if (!off) {
        g_dsiRefused = true;
        alog("key hook DSI: %s (base %#x) does not call DSIClientDataResponse through a word we can change: never "
             "installed", name, (unsigned)base);
        return false;
    }
    void** slot = (void**)(base + off);
    if (*slot != fn) {
        static bool s_logged = false;
        if (!s_logged) alog("key hook DSI: GOT slot %p holds %p, not DSIClientDataResponse %p: waiting", (void*)slot, *slot, fn);
        s_logged = true;
        return false;
    }
    g_dsiTested = strstr(name, "libsys_dsi_base.gpp.so.4") && (uintptr_t)fn - base == kDsiFnOff && off == kDsiGotOff;
    alog("key hook DSI: DSIClientDataResponse %p in %s at base %#x: function +%#x, GOT slot +%#x (%s)", fn, name,
         (unsigned)base, (unsigned)((uintptr_t)fn - base), (unsigned)off,
         g_dsiTested ? "as in the tested firmware" : "other offsets than in the tested firmware");
    g_dsiReal = (DsiFn)fn;
    g_dsiSlot = slot;
    return true;
}

void armDsi() {
    if (g_dsiArmed) return;
    g_mostCb = 0;
    g_mostCbLogged = false;
    g_dsiAll = g_dsiParsed = g_dsiInsane = 0;          // before the slot: the MOST thread counts from then on
    g_dsiFailLogged = g_dsiInputs = g_dsiKept = 0;
    g_dsiRawLeft = 1;
    nbt::keyhook::barrier();
    *g_dsiSlot = (void*)&khDsiHook;
    nbt::keyhook::barrier();
    g_dsiArmed = true;
    alog("key hook DSI: installed");
}

void logMostCb() {
    if (g_mostCbLogged || !g_mostCb) return;
    g_mostCbLogged = true;
    alog("key hook DSI: MOST client learned from a controller message: callback %#x (%s)", (unsigned)g_mostCb,
         g_untested ? "untested firmware" : g_mostCb == kMostDispatch ? "as expected on this firmware"
                                                                      : "NOT the one expected on this firmware");
}

void disarmDsi(const char* why) {
    if (!g_dsiArmed) return;
    *g_dsiSlot = (void*)g_dsiReal;
    nbt::keyhook::barrier();
    g_dsiArmed = false;
    logMostCb();
    if (!g_mostCb) alog("key hook DSI: MOST client never learned: no controller message arrived");
    if (g_caughtUp) alog("key hook DSI: iDrive was given the real knob position %u times on the blank page", (unsigned)g_caughtUp);
    alog("key hook DSI: removed (%s): %u iDrive MOST messages, %u parsed as ProcessMessage, %u unreadable streams, %u "
         "controller / favourite messages, %u kept from iDrive; %u records lost",
         why, (unsigned)g_dsiAll, (unsigned)g_dsiParsed, (unsigned)g_dsiInsane, g_dsiInputs, g_dsiKept,
         g_dsiRing.lost());
}

// One line per message of the newer controller, what happened to each key in it.
void logRecord35(const nbt::dsihook::Record& r, const char* data) {
    static bool s_told = false;
    if (!s_told) alog("key hook: this car has the newer controller (CCS35up, C46 / C47): the hook was NEVER TESTED on a car "
                      "with it, please report how it went with this log");
    s_told = true;
    const char* const kept = g_block ? "kept from iDrive" : "would be kept from iDrive (log only)";
    char what[320];
    size_t n = 0;
    what[0] = 0;
    for (int g = 0; g < nbt::keyhook::kTurn && n < sizeof(what); ++g) {
        const unsigned bit = 1u << g;
        const bool down = ((r.downKept | r.downPassed) & bit) != 0;
        if (!down && !((r.upKept | r.upPassed) & bit)) continue;
        n += snprintf(what + n, sizeof(what) - n, " %s %s -> %s;", nbt::keyown::groupName(g), down ? "down" : "up",
                      ((r.downKept | r.upKept) & bit) ? kept : "iDrive");
    }
    if (r.turn >= 0 && n < sizeof(what))
        n += snprintf(what + n, sizeof(what) - n, " TURN -> %s (%s);", nbt::keyhook::blocks(r.turn) ? kept : "iDrive",
                      nbt::keyhook::verdictName(r.turn));
    if (r.verdict >= 0 && n < sizeof(what))
        n += snprintf(what + n, sizeof(what) - n, " (%s)", nbt::keyhook::verdictName(r.verdict));
    if (r.shift && n < sizeof(what)) snprintf(what + n, sizeof(what) - n, " %d kept turns taken off", (int)r.shift);
    alog("key hook: [%u] %03X%s%s%s", (unsigned)r.ms, (unsigned)r.fkt, data, what[0] ? what : " no change",
         r.edited ? " [iDrive's copy changed]" : "");
}

void logDsiRecord(const nbt::dsihook::Record& r) {
    char data[3 * nbt::dsihook::kDataKeep + 1];
    data[0] = 0;
    for (unsigned k = 0; k < r.dataKept; ++k) snprintf(data + 3 * k, 4, " %02x", r.data[k]);
    if (r.result == nbt::dsihook::kOk) {
        const bool input = !r.raw;                       // a raw sample is any message
        if (input) ++g_dsiInputs;
        if (r.dropped || r.downKept || r.upKept || r.turn == nbt::keyhook::kBlock) ++g_dsiKept;
        if (r.ccs35) { logRecord35(r, data); return; }
        if (r.verdict >= 0 && r.fkt == 0xC10) {
            char moved[48];
            moved[0] = 0;
            if (r.shift) snprintf(moved, sizeof(moved), ", %d kept turns taken off", (int)r.shift);
            alog("key hook: [%u]%s TURN -> %s (%s%s)", (unsigned)r.ms, data,
                 r.dropped ? "kept from iDrive" : nbt::keyhook::blocks(r.verdict) ? "would be kept from iDrive (log only)"
                                                                                 : "iDrive",
                 nbt::keyhook::verdictName(r.verdict), moved);
            return;
        }
        if (r.verdict >= 0) {
            static const char* const kStatus[4] = { "up", "down", "held", "same" };
            alog("key hook: [%u]%s %s %s -> %s (%s)", (unsigned)r.ms, data, nbt::keyown::groupName(nbt::keyhook::groupOf(r.data)),
                 r.data[3] < 4 ? kStatus[r.data[3]] : "?",
                 r.dropped ? "kept from iDrive" : nbt::keyhook::blocks(r.verdict) ? "would be kept from iDrive (log only)"
                                                                                 : "iDrive", nbt::keyhook::verdictName(r.verdict));
            return;
        }
        alog("key hook DSI: [%u] %02X/%02X %03X op %X word %u target %04x source %04x (cmd %#x addr type %u) data %d:%s%s",
             (unsigned)r.ms, r.fblock, r.inst, (unsigned)r.fkt, (unsigned)r.op, (unsigned)r.word,
             (unsigned)r.target, (unsigned)r.source, (unsigned)r.cmd, (unsigned)r.addrType, (int)r.dataLen, data,
             input ? "" : " (layout sample)");
    } else if (r.result != nbt::dsihook::kNotProcessMessage || r.raw) {
        if (r.result != nbt::dsihook::kNotProcessMessage && ++g_dsiFailLogged > 5) return;
        alog("key hook DSI: [%u] %s (cmd %#x id %#x)", (unsigned)r.ms, nbt::dsihook::resultName(r.result),
             (unsigned)r.cmd, (unsigned)r.id);
    }
    if (r.raw) {
        char hex[3 * nbt::dsihook::kRawKeep + 1];
        hex[0] = 0;
        for (unsigned k = 0; k < r.rawLen; ++k) snprintf(hex + 3 * k, 4, " %02x", r.rawBytes[k]);
        alog("key hook DSI: raw from the header:%s", hex);
    }
}

bool writeFileText(const char* name, const char* text) {
    nbt::makeDataDir();
    const nbt::FilePath p = nbt::dataFile(name);
    int fd = open(p.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return false;
    const size_t n = strlen(text);
    const bool ok = write(fd, text, n) == (ssize_t)n;
    fsync(fd);
    close(fd);
    return ok;
}

// The marker counts only with this text in it. Before it is deleted it is overwritten, which can be forced to flash: a
// deletion alone could be undone by the power going off right after it.
bool writeMarker() {
    g_markerOn = writeFileText(kMarkerName, "armed\n");
    return g_markerOn;
}
void deleteMarker() {
    if (!g_markerOn) return;
    writeFileText(kMarkerName, "clean\n");
    unlink(nbt::dataFile(kMarkerName).c_str());
    g_markerOn = false;
}
bool markerLeft() {
    char t[8] = { 0 };
    const int fd = open(nbt::dataFile(kMarkerName).c_str(), O_RDONLY);
    if (fd < 0) return false;
    const ssize_t n = read(fd, t, sizeof(t) - 1);
    close(fd);
    return n >= 5 && strncmp(t, "armed", 5) == 0;
}

// Is this the iDrive build the hook was tested on? Decides only whether it may go in without the override.
bool testedBuild() {
    if (g_pretendUntested) return false;
    static int s_done = 0;                               // 0 not looked yet, 1 yes, -1 no
    if (s_done) return s_done > 0;
    const uintptr_t vt = (uintptr_t)dlsym(RTLD_DEFAULT, "_ZTVN24CPxyCentralControlSystem14CccsPushButtonE");
    const uintptr_t ru = (uintptr_t)dlsym(RTLD_DEFAULT, "_Z9readUByteP10IHmiStreamRh");
    s_done = vt == kTestedVtable && ru == kTestedReadUByte ? 1 : -1;
    alog("key hook: %s (CccsPushButton vtable %#x, readUByte %#x; tested: %#x, %#x)",
         s_done > 0 ? "the iDrive build it was tested on" : "not the iDrive build it was tested on", (unsigned)vt, (unsigned)ru,
         (unsigned)kTestedVtable, (unsigned)kTestedReadUByte);
    return s_done > 0;
}

// Keeps this library loaded until HmiMain3D exits: one extra dlopen reference, never closed. Taking the hook out only
// stops new calls; iDrive's MOST thread can still be inside khDsiHook when the app is destroyed, and must not return into
// unmapped code. Same approach as #369. Called once, right before the first install; false = the hook is not installed.
bool pinLibrary() {
    static int s_done = 0;                               // 0 not tried, 1 ok, -1 refused
    if (s_done) return s_done > 0;
    s_done = -1;
    Dl_info self;
    memset(&self, 0, sizeof(self));
    dladdr((void*)&nbtKeyHookAnchor, &self);
    // The loader's own name for us first; it may be a bare file name, so then the places the iDrive app is installed.
    const char* const paths[] = { self.dli_fname, "/opt/hmi/ID5/data/ro/Plugins/NbtAad/libNbtAad.so",
                                  "/opt/hmi/data/ro/Plugins/NbtAad/libNbtAad.so",
                                  "/var/opt/hmi/data/ID5/Plugins/NbtAad/libNbtAad.so" };
    for (unsigned i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
        if (!paths[i] || !paths[i][0]) continue;
        void* h = dlopen(paths[i], RTLD_NOW | RTLD_LOCAL);
        if (!h) continue;
        if (dlsym(h, "nbtKeyHookAnchor") == (void*)&nbtKeyHookAnchor) {   // this very copy, not another file's
            alog("key hook: library kept loaded (%s)", paths[i]);
            s_done = 1;
            return true;
        }
        dlclose(h);
    }
    alog("key hook: cannot keep our library loaded (the loader calls it %s): never installed",
         self.dli_fname ? self.dli_fname : "(null)");
    return false;
}

void arm(int mode) {
    if (g_markerRule.wantedAtInstall()) {
        if (!writeMarker()) { alog("key hook: cannot write the %s marker: not installed", kMarkerName); return; }
    }
    g_tracker.reset();
    g_turns.reset();
    g_state35.reset();
    g_leaving = false;
    g_restartWanted = g_restartSent = 0;
    g_caughtUp = 0;
    g_block = nbt::keyhook::baseMode(mode) == nbt::keyhook::kModeBlock ? 1 : 0;
    nbt::keyhook::barrier();
    g_armed = true;
    g_armedMs = g_workingMs = nowMs();
    armDsi();
    alog("key hook: installed (%s; %s%s)", g_block ? "keeps Android Auto's keys from iDrive" : "log only",
         g_markerOn ? "marker keyhook-armed on flash until it has been in long enough or is removed cleanly"
                    : "no marker: it was in long enough before",
         g_untested ? "; UNTESTED FIRMWARE, please report how it went with this log" : "");
}

void disarm(const char* why) {
    if (!g_armed) return;
    disarmDsi(why);
    g_armed = false;
    deleteMarker();
    const unsigned secs = (unsigned)((nowMs() - g_armedMs) / 1000u);
    alog("key hook: removed (%s) after %u s", why, secs);
}

// The tick runs on iDrive's plugin thread pool, finalize on another thread: a tick already running must not put the hook
// back in after shutdown() took it out.
pthread_mutex_t g_lifeMutex = PTHREAD_MUTEX_INITIALIZER;
bool g_finalized = false;
struct LifeLock {
    LifeLock() { pthread_mutex_lock(&g_lifeMutex); }
    ~LifeLock() { pthread_mutex_unlock(&g_lifeMutex); }
};

// What the caller knows, once a second.
struct TickIn {
    int modeField;       // nbt-aad's state file field 8 (0 when it is not running or older)
    bool daemonAlive;
    bool connected;      // a phone is connected
};

void tick(const TickIn& t) {
    LifeLock lock;
    if (g_finalized) return;
    static bool s_started = false;
    if (!s_started) {
        s_started = true;
        // The marker survived: the last hooked session did not end with a clean removal.
        if (markerLeft()) {
            writeFileText(kOffName, "the key hook was in when iDrive last stopped\n");
            unlink(nbt::dataFile(kMarkerName).c_str());
            alog("key hook: the %s marker was still on flash at start (iDrive stopped while the hook was in: a crash, a "
                 "reset or the power going off): the key hook stays off until %s is deleted", kMarkerName,
                 nbt::dataFile(kOffName).c_str());
        }
    }
    {
        static nbt::dsihook::Record d;                    // static: 120 bytes, the tick's stack is the app's
        while (g_dsiRing.next(&d)) logDsiRecord(d);
    }
    if (g_dsiArmed) logMostCb();
    static uint32_t s_lostLogged = 0;
    if (g_dsiRing.lost() != s_lostLogged) { alog("key hook: %u log records lost", g_dsiRing.lost() - s_lostLogged); s_lostLogged = g_dsiRing.lost(); }

    nbt::keyhook::ArmIn a;
    a.modeField = t.daemonAlive ? t.modeField : 0;
    a.daemonAlive = t.daemonAlive;
    a.connected = t.connected;
    a.disabled = fileExists(nbt::dataFile(kOffName).c_str());
    const char* no = nbt::keyhook::armRefusal(a);
    if (!no && !g_armed) {                               // the firmware, only once everything else allows it
        if (!resolveDsi()) no = "the DSI library is not one it can go into";
        else {
            const bool build = testedBuild();            // always asked: it logs what it found
            g_untested = !build || !g_dsiTested;
            if (g_untested && !nbt::keyhook::untestedOk(a.modeField))
                no = "this firmware was never tested (NBT_KEY_BLOCK_ALLOW_UNTESTED_FIRMWARE_VERSIONS=1 in nbt-aad.env allows it)";
        }
    }
    if (!no && !g_armed && !pinLibrary()) no = "our library cannot be kept loaded";
    static bool s_caughtUpTold = false;
    if (g_caughtUp && !s_caughtUpTold) {
        s_caughtUpTold = true;
        alog("key hook: turns kept from iDrive are given to it on the blank page, where they move nothing");
    }
    if (g_restartSent) {
        g_restartSent = 0;
        alog("key hook: asked iDrive to restart the knob position");
    }
    if (g_armed && !g_leaving && g_markerRule.tick(nowMs() - g_workingMs) && g_markerOn) {
        deleteMarker();
        alog("key hook: in for %u s without a crash: %s deleted", (unsigned)(nbt::keyhook::kProvenMs / 1000u), kMarkerName);
    }
    static const char* s_lastNo = NULL;
    if (no && g_armed) {                                 // no new press is kept from here on; only then look what is open
        g_heartbeatMs = 0;
        nbt::keyhook::barrier();
    }
    const bool turnsApart = g_turns.shift() || g_state35.shift();
    if (no && g_armed && (turnsApart || g_tracker.keptOpen() || g_state35.keptOpen())) {
        // Everything new goes to iDrive again, but it does not know about some turns: the hook stays to take
        // them off its positions until iDrive starts them afresh, which its main menu does. With the newer controller that
        // happens only when iDrive activates it again, so there the hook usually stays until the end of the drive.
        // The same for a press it was not shown: the hook stays until it has kept the release as well.
        if (!g_leaving && !turnsApart) alog("key hook: %s: iDrive gets every new press; the hook comes out when the kept key "
                                            "still held is let go", no);
        else if (!g_leaving) alog("key hook: %s: iDrive gets everything; the hook comes out when iDrive restarts the knob position "
                             "(%d turns apart)", no, g_turns.shift() ? g_turns.shift() : g_state35.shift());
        if (!g_leaving && g_turns.shift()) g_restartWanted = 1;   // once; unanswered, its main menu still does it
        if (g_markerOn) {                                // iDrive gets everything and is fine: not a crash from here on
            deleteMarker();
            alog("key hook: %s deleted: nothing is kept any more", kMarkerName);
        }
        g_leaving = true;
        return;
    }
    if (!no && g_armed && g_leaving) {                   // the phone is back before the hook could come out
        g_restartWanted = 0;
        if (g_markerRule.wantedAtInstall() && !writeMarker()) return;   // still passing everything; next tick again
        g_workingMs = nowMs();
        alog("key hook: keeps Android Auto's keys again%s", g_markerOn ? " (new marker)" : "");
    }
    g_leaving = false;
    if (no) {
        if (g_armed) disarm(no);
        if (no != s_lastNo && a.daemonAlive && nbt::keyhook::baseMode(a.modeField) != nbt::keyhook::kModeOff)
            alog("key hook: not installed: %s", no);
        s_lastNo = no;
        g_heartbeatMs = 0;
        return;
    }
    s_lastNo = NULL;
    if (g_ownFd < 0) {
        const int fd = open(nbt::keyown::kPath, O_RDONLY);
        if (fd >= 0) fcntl(fd, F_SETFD, FD_CLOEXEC);     // nbt-aad's file outlives nbt-aad: one open for good
        g_ownFd = fd;
    }
    nbt::keyhook::barrier();
    g_heartbeatMs = nowMs() | 1u;                        // last: the hook trusts the record only while this is fresh
    if (!g_armed) arm(a.modeField);
    else g_block = nbt::keyhook::baseMode(a.modeField) == nbt::keyhook::kModeBlock ? 1 : 0;   // nbt-aad came back with another mode
}

// Presses really are being kept from iDrive: nbt-aad then acts on them alone (it is told once a second and on a change).
bool blocking() { return g_armed && !g_leaving && g_dsiArmed && g_block && g_ownFd >= 0; }

// The app is going away: take the hook out. A call already inside khDsiHook still finishes (pinLibrary).
// No tick puts it back in, until start().
void shutdown() {
    LifeLock lock;
    g_finalized = true;
    g_heartbeatMs = 0;
    disarm("the iDrive app is finalized");
}
void start() { LifeLock lock; g_finalized = false; }     // the app (also one created again in this HmiMain3D) starts polling

uint32_t heartbeatMs() { return g_heartbeatMs; }         // 0: the hook passes everything

}  // namespace keyhookimpl

#endif
