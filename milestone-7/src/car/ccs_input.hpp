// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_CCS_INPUT_HPP
#define CAR_CCS_INPUT_HPP

#include <stddef.h>
#include <stdint.h>
#include "car/ccs_config.hpp"
#include "car/ccs_decoder.hpp"
#include "car/mfl.hpp"
#include "car/ptt.hpp"
#include "most/client.hpp"

namespace nbt {
namespace car {

typedef void (*CcsEventCb)(const CcsEvent& ev, void* user);

// iDrive controller input for the daemon (default on; NBT_KNOB=0 disables).
// A consumer of the observe-only MOST client: it receives copies of the controller's status messages (FBlock 0xE5, any
// instance: CcsDecoder picks its own) and of the steering wheel's block (FBlock 0x15, any instance): the voice button
// (car/ptt.hpp) and the buttons MflDecoder turns into media keys (car/mfl.hpp, NBT_MFL_*), and decodes them. Nothing is ever sent to the controller. The HMI keeps receiving the same events.
// The event callback runs on the DSI callback thread: see the handler rules in most/client.hpp.
// When the MOST link stops being up, held keys get a release with CcsEvent::cancel set, because the real release may never
// arrive, and the voice button forgets its press.
class CcsInput {
public:
    CcsInput();

    // Before the client's start(). False: the client has no room for the routes or keys, and the controller stays silent.
    bool attach(most::Client& client, const CcsConfig& cfg, CcsEventCb cb, void* user);

    // Hard-key slots whose presses go to the phone (bit n = slot n, CcsDecoder order), 0 before attach(). For the iDrive
    // app's key hook (car/key_owner.hpp).
    uint32_t phoneKeyMask() const {
        uint32_t m = 0;
        if (!cb_) return 0;
        for (int s = 0; s < CCS_SLOTS; ++s) if (dec_.slotKey(s)) m |= 1u << s;
        return m;
    }
    bool attached() const { return cb_ != NULL; }
    int hookProtocol() const { return dec_.hookProtocol(); }

private:
    static void controllerTramp(const most::View& m, void* self);
    static void pttTramp(const most::View& m, void* self);
    static void mflTramp(const most::View& m, void* self);
    static void linkTramp(most::LinkState s, void* self);
    void onController(const most::View& m);
    void onPtt(const most::View& m);
    void onMfl(const most::View& m);
    void onLink(most::LinkState s);
    // Controller buttons page (car/key_assign.hpp): true when this hard-key event chose a button for the page (the
    // press, its repeats and its release then never reach the phone).
    bool learnTakes(const CcsEvent& ev);
    bool saveKeyFile(int slot, uint32_t key);

    CcsDecoder dec_;
    MflDecoder mfl_;
    PttTracker ptt_;
    bool pttAssistant_;
    int lastRotary_;        // last MFL thumb-wheel rotation value (fkt C30), -1 = none yet
    bool wheelLog_;         // NBT_KOMBI_LIST: one raw line per steering-wheel block frame (finding the codes)
    CcsEventCb cb_;
    void* user_;
    unsigned statusLogged_;    // CCS35up status messages seen, for the first few log lines
    unsigned ccsLogged_;       // older CCS protocol lines logged
    bool envSet_[CCS_SLOTS];   // NBT_KEY_<SLOT> in nbt-aad.env: the page cannot change that button
    int learnSwallow_;         // slot whose press chose a button on the page, until its release; -1 none
};

} // namespace car
} // namespace nbt

#endif
