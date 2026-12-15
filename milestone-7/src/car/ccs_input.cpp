// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "car/ccs_input.hpp"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "car/key_assign.hpp"
#include "nbt_paths.hpp"

namespace nbt {
namespace car {

namespace {

const uint8_t kFBlockController = 0xE5;
const uint8_t kFBlockSteeringWheel = 0x15;
const int kFktPttButton1 = 0x512;

// Registered as device controllers, as test_controls does. Delivery itself is switched on by the client's subscriptions
// (GPS arrived with no key), but E5 and 15 without their keys is untested on the car.
const uint16_t kDevCtrlKeys[] = { 0xE510, 0xE503, 0xE505, 0xE512, 0xE514, 0xE501, 0xE502, 0x1502 };

// MflEvent -> the event form the daemon already handles (kind 1 = key).
CcsEvent makeMflCcsEvent(const MflEvent& e) {
    CcsEvent ev;
    ev.kind = 1;
    ev.keycode = e.keycode;
    ev.down = e.down;
    ev.delta = e.turn;
    ev.what = e.what;
    ev.cancel = 0;
    return ev;
}

} // namespace

CcsInput::CcsInput()
    : pttAssistant_(false), lastRotary_(-1), wheelLog_(false), cb_(NULL), user_(NULL),
      statusLogged_(0), ccsLogged_(0), learnSwallow_(-1) {
    for (int s = 0; s < CCS_SLOTS; ++s) envSet_[s] = false;
}

bool CcsInput::attach(most::Client& client, const CcsConfig& cfg, CcsEventCb cb, void* user) {
    cb_ = cb;
    user_ = user;
    // The iDrive menu's Controller buttons page (data dir file "keys") for the buttons nbt-aad.env leaves alone.
    CcsConfig c = cfg;
    char keyText[256];
    const bool keyFile = nbt::flagText(keys::kKeyFileName, keyText, sizeof(keyText));
    const int fromPage = keyFile ? applyKeyFile(c, keyText) : 0;
    applyCcsConfig(c, dec_);
    for (int s = 0; s < CCS_SLOTS; ++s) envSet_[s] = c.slotEnv[s];
    pttAssistant_ = cfg.pttAssistant;
    wheelLog_ = kombiListEnabled();      // here, not in the (static) constructor: main() sets the default first
    printf("[Knob] iDrive controller input: instance %02X (CCS35up C46/C47) or %02X (CCS C10/C20), rotary%s, keys:",
           cfg.inst, cfg.ccsInst, cfg.invert ? " inverted" : "");
    for (int s = 0; s < CCS_SLOTS; ++s) printf(" %s=%u", CcsDecoder::slotName(s), dec_.slotKey(s));
    printf("\n");
    if (keyFile) {
        keys::Map m;
        keys::parse(keyText, m);
        printf("[Knob] Controller buttons page (%s): %d button(s) applied:", keys::kKeyFileName, fromPage);
        for (int s = 0; s < CCS_SLOTS; ++s)
            if (m.set[s]) printf(" %s=%u%s", keys::slotName(s), m.key[s], c.slotEnv[s] ? " (NBT_KEY_ in nbt-aad.env wins)" : "");
        printf("\n");
    }

    // Steering wheel media keys (car/mfl.hpp): fkt (+ value for the roller) -> key, read from NBT_MFL_*. One broad route
    // on the block covers whatever the wheel sends; onMfl skips the voice button, which pttTramp handles.
    mfl_.setConfig(readMflConfig());
    {
        const MflConfig& mc = mfl_.config();
        printf("[MFL] steering-wheel keys:");
        if (!mc.n) printf(" none mapped");
        for (int i = 0; i < mc.n; ++i) {
            if (mc.b[i].key == kMflWheelKey) printf(" %s=%03X->cluster media selection", mc.b[i].what, mc.b[i].fkt);
            else if (mc.b[i].value < 0) printf(" %s=%03X->%u", mc.b[i].what, mc.b[i].fkt, mc.b[i].key);
            else printf(" %s=%03X:%02X->%u", mc.b[i].what, mc.b[i].fkt, (unsigned)mc.b[i].value, mc.b[i].key);
        }
        printf(", recon log %s\n", mc.log ? "on (NBT_MFL_LOG=0 silences)" : "off");
    }

    bool ok = client.addRoute(kFBlockController, most::kAny, most::kAny, most::kAny, &CcsInput::controllerTramp, this) &&
              client.addRoute(kFBlockSteeringWheel, most::kAny, kFktPttButton1, most::kOpStatus, &CcsInput::pttTramp, this) &&
              client.addRoute(kFBlockSteeringWheel, most::kAny, most::kAny, most::kAny, &CcsInput::mflTramp, this) &&
              client.addLinkListener(&CcsInput::linkTramp, this);
    for (size_t i = 0; ok && i < sizeof(kDevCtrlKeys) / sizeof(kDevCtrlKeys[0]); ++i) ok = client.addDevCtrl(kDevCtrlKeys[i]);
    if (!ok) printf("[Knob] no room on the MOST client: knob/keys disabled\n");
    return ok;
}

void CcsInput::controllerTramp(const most::View& m, void* self) { static_cast<CcsInput*>(self)->onController(m); }
void CcsInput::pttTramp(const most::View& m, void* self) { static_cast<CcsInput*>(self)->onPtt(m); }
void CcsInput::mflTramp(const most::View& m, void* self) { static_cast<CcsInput*>(self)->onMfl(m); }
void CcsInput::linkTramp(most::LinkState s, void* self) { static_cast<CcsInput*>(self)->onLink(s); }

void CcsInput::onLink(most::LinkState s) {
    if (s == most::kUp) return;
    ptt_.reset();
    mfl_.reset();
    CcsEvent ev[CCS_MAX_RESET_EVENTS];
    int n = dec_.reset(ev, CCS_MAX_RESET_EVENTS);
    for (int i = 0; i < n; ++i) {
        printf("[Knob] %s released: MOST link %s\n", ev[i].what, most::linkStateName(s));
        if (cb_ && ev[i].keycode) cb_(ev[i], user_);
    }
}

// The steering-wheel voice button: see car/ptt.hpp. A long press sends the Assistant key (AA keycode 84 SEARCH,
// advertised on input channel 7) unless NBT_PTT_ASSISTANT=0; a short press is only logged (iDrive's voice).
void CcsInput::onPtt(const most::View& m) {
    if (m.len == 0) return;
    unsigned v = m.data[0];
    PttTracker::Result r = ptt_.feed((uint8_t)v, m.rxMs);
    if (r.kind == PttTracker::kPressed) {
        printf("[PTT] voice button pressed (15/%02X fkt 512 = 01)\n", m.inst);
        return;
    }
    if (r.kind == PttTracker::kIgnored) { printf("[PTT] voice button state %u (ignored)\n", v); return; }
    if (r.kind == PttTracker::kCancelled) { printf("[PTT] voice button cancelled\n"); return; }
    bool lng = r.kind == PttTracker::kReleasedLong;
    printf("[PTT] voice button released after %u ms (%s press%s)\n", (unsigned)r.heldMs, lng ? "long" : "short",
           lng ? (pttAssistant_ ? ": Google Assistant" : ": nothing sent (NBT_PTT_ASSISTANT=0)") : ": iDrive voice");
    if (lng && pttAssistant_ && cb_) {
        CcsEvent ev;
        ev.kind = 1; ev.keycode = AAK_SEARCH; ev.delta = 0; ev.what = "PTT"; ev.cancel = 0;
        ev.down = 1; cb_(ev, user_);
        ev.down = 0; cb_(ev, user_);
    }
}

// Steering-wheel buttons other than the voice one: MflDecoder maps the configured fkts to AA media keys and logs every
// function the block carries once, so the mapping can be read off a single drive (car/mfl.hpp).
void CcsInput::onMfl(const most::View& m) {
    // The cluster's own list has no wheel input: the wheel goes to the head unit, so the daemon reads it here. While our
    // pop-up is up (NBT_KOMBI_LIST) every frame of the block gets one raw line - if the C30 / C31 guess is ever wrong,
    // the next car log names the function that really carries the turn / the press. The voice button (512) keeps its own
    // tracker line, and nothing here is sent back on MOST: iDrive receives the same frames and still acts on them.
    if (wheelLog_ && m.fkt != kFktPttButton1) {
        printf("[KombiList] wheel event: fblock=0x%02X inst=0x%02X fkt=%03X op=%X len=%u data=", m.fblock, m.inst, m.fkt,
               m.op, (unsigned)m.len);
        for (size_t i = 0; i < m.len && i < 8; ++i) printf("%s%02x", i ? " " : "", m.data[i]);
        printf("%s\n", m.len ? "" : "-");
    }
    if (m.fkt == kFktPttButton1) return;   // pttTramp owns it
    // Thumb-wheel rotation (fkt C30, rest 7f): every message goes out as "MFL_ROTARY", delta = value - 7f. Never a key
    // for the phone: the daemon uses it to tell which row of the cluster's track list a press means (issue #299).
    // down = 1 marks a repeat of the last value. On the F30 (car log 2026-12-07) each message is one wheel event whose
    // value is the movement since the last one (80 = one notch up, 7e = one down, 7b = four down) and the value does not
    // go back to 7f between notches, so a repeat is another notch the same way; on the J29 a notch is 7f -> 83 -> 80 -> 7f.
    if (m.fkt == 0xC30 && m.len >= 1) {
        const bool repeat = (int)m.data[0] == lastRotary_;
        lastRotary_ = m.data[0];
        if (cb_) {
            CcsEvent r;
            r.kind = 2; r.keycode = 0; r.down = repeat ? 1 : 0; r.delta = (int)m.data[0] - 0x7F; r.what = "MFL_ROTARY";
            r.cancel = 0;
            cb_(r, user_);
        }
    }
    MflEvent ev[2];
    int n = mfl_.feed(m.fkt, m.op, m.len ? m.data : NULL, m.len, ev, 2, m.rxMs);
    for (int i = 0; i < n; ++i) {
        if (ev[i].keycode == kMflWheelKey) printf("[MFL] %s %s\n", ev[i].what, ev[i].down ? "down" : "up");
        else printf("[MFL] %s %s -> AA key %u\n", ev[i].what, ev[i].down ? "down" : "up", ev[i].keycode);
        if (cb_) cb_(makeMflCcsEvent(ev[i]), user_);
    }
}

void CcsInput::onController(const most::View& m) {
    if (m.fkt == 0xC10 || m.fkt == 0xC20) {
        // Older CCS controller protocol: layout from the firmware, not yet confirmed on a car -> log raw.
        if (ccsLogged_ < 40) {
            ++ccsLogged_;
            printf("[Knob] E5/%02X fkt=%03X op=%X len=%u (CCS protocol):", m.inst, m.fkt, m.op, (unsigned)m.len);
            for (size_t i = 0; i < m.len && i < 16; ++i) printf(" %02x", m.data[i]);
            printf("\n");
        }
    }
    if (m.fkt == 0xC46 || m.fkt == 0xC47 || m.fkt == 0xC4F) {
        ++statusLogged_;
        if (statusLogged_ <= 3 || (m.fkt == 0xC46 && m.len >= 7 && (m.data[3] || m.data[5] || m.data[6]))) {
            printf("[Knob] E5/%02X fkt=%03X op=%X len=%u:", m.inst, m.fkt, m.op, (unsigned)m.len);
            for (size_t i = 0; i < m.len && i < 16; ++i) printf(" %02x", m.data[i]);
            printf("\n");
        }
    }
    CcsEvent ev[16];
    int n = dec_.feed(m.fblock, m.inst, m.fkt, m.op, m.len ? m.data : NULL, m.len, ev, 16);
    for (int i = 0; i < n; ++i) {
        if (ev[i].kind == 2)
            printf("[Knob] %s delta=%d -> AA relative key %u\n", ev[i].what, ev[i].delta, ev[i].keycode);
        else
            printf("[Knob] %s %s -> AA key %u%s\n", ev[i].what, ev[i].down ? "down" : "up", ev[i].keycode,
                   ev[i].keycode ? "" : " (unmapped, not sent)");
        if (ev[i].kind == 1 && learnTakes(ev[i])) continue;   // the press chose a button on the Controller buttons page
        if (cb_ && (ev[i].kind == 2 || ev[i].keycode)) cb_(ev[i], user_);
    }
}

// Controller buttons page: while the iDrive app's request is fresh (it rewrites it every second while a press-a-button
// page is up), the next hard key gets the requested key. Here, not in main.cpp: unmapped keys (OPTION by default) never
// reach the callback, and the decoder is ours to change at once. iDrive gets the same press and opens that button's own
// screen; the app brings its page back when it reads the answer.
bool CcsInput::learnTakes(const CcsEvent& ev) {
    const int slot = keys::slotByName(ev.what);
    if (slot < 0) return false;
    if (learnSwallow_ == slot) {                      // the rest of the press that chose: repeats and the release
        if (!ev.down) learnSwallow_ = -1;
        return true;
    }
    if (!ev.down || ev.cancel) return false;
    struct stat st;
    if (stat(keys::kLearnPath, &st) != 0) return false;
    char req[32] = "";
    FILE* f = fopen(keys::kLearnPath, "r");
    if (f) { size_t k = fread(req, 1, sizeof(req) - 1, f); req[k] = 0; fclose(f); }
    uint32_t key = 0;
    const bool fresh = keys::fresh((long)st.st_mtime, (long)time(NULL)) && keys::parseRequest(req, key);
    const keys::Learn l = keys::decide(fresh, slot, envSet_[slot]);
    if (l == keys::kLearnNone) return false;
    unlink(keys::kLearnPath);
    bool saved = false;
    if (l == keys::kLearnAssign) {
        dec_.setSlotKey(slot, key);
        saved = saveKeyFile(slot, key);
    }
    const std::string done = keys::doneText(l, slot, key);
    char next[64];
    snprintf(next, sizeof(next), "%s.next", keys::kLearnDonePath);
    FILE* d = fopen(next, "w");
    if (d) {
        fputs(done.c_str(), d);
        fclose(d);
        rename(next, keys::kLearnDonePath);
    }
    if (l == keys::kLearnCancel) {
        printf("[Keys] %s pressed on the Controller buttons page: cancelled\n", keys::buttonLabel(slot));
        return false;                                 // MENU / BACK keep doing their job
    }
    if (l == keys::kLearnEnv)
        printf("[Keys] %s pressed on the Controller buttons page: NBT_KEY_%s in nbt-aad.env sets that button, not changed\n",
               keys::buttonLabel(slot), keys::slotName(slot));
    else
        printf("[Keys] %s now sends AA key %u (Controller buttons page)%s\n", keys::buttonLabel(slot), key,
               saved ? "" : ": NOT saved, gone at the next start");
    learnSwallow_ = slot;
    return true;
}

// The page's file with one button changed: the default key is no entry, an empty map no file.
bool CcsInput::saveKeyFile(int slot, uint32_t key) {
    char text[256];
    keys::Map m;
    if (nbt::flagText(keys::kKeyFileName, text, sizeof(text))) keys::parse(text, m);
    keys::put(m, slot, key);
    const nbt::FilePath file = nbt::dataFile(keys::kKeyFileName);
    if (m.empty()) return unlink(file.c_str()) == 0 || access(file.c_str(), F_OK) != 0;
    nbt::makeDataDir();
    const nbt::FilePath next = nbt::dataFile("keys.next");
    FILE* f = fopen(next.c_str(), "w");
    if (!f) { printf("[Keys] cannot write %s\n", next.c_str()); return false; }
    const std::string t = keys::format(m);
    bool ok = fputs(t.c_str(), f) >= 0;
    if (fclose(f) != 0) ok = false;
    if (ok && rename(next.c_str(), file.c_str()) == 0) return true;
    unlink(next.c_str());
    printf("[Keys] cannot save %s\n", file.c_str());
    return false;
}

} // namespace car
} // namespace nbt
