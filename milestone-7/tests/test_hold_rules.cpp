// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for rhmiapp/hold_rules.hpp: replays #400 (F30, NBTevo_Y24073J, v1.9.124) - a driving-mode change, iDrive's
// mode display (context 1695) holds state 13's focus for ~8 s, "Show iDrive warnings" off - and #466 (F30,
// NBTevo_Y24073J, v1.9.132, browser audio) - iDrive opens its Media/Radio screen 200-450 ms after nbt-aad asks for its
// own audio source.
#include "../rhmiapp/hold_rules.hpp"
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>

using namespace nbt;

struct Result { int asideAt; int reholds; int waits; };

// The focus-loss branch of serviceHold() at the 1 s status poll: two unfocused polls in a row, then a decision; the
// change counts as driver input for 5 s (driverInputNow), whole seconds as time() gives them. withFix = false is the
// rule before the fix (no driving-mode display input).
static Result replay(double changeAt, double focusLost, double focusBack, bool warnings, bool withFix, bool reverse = false,
                     double until = 0) {
    Result r = { -1, 0, 0 };
    long change = (long)floor(changeAt);
    int unfocused = 0;
    bool unfocusedInput = false;
    if (until <= 0) until = focusBack + 5;
    for (double t = floor(focusLost) + 0.1; t < until; t += 1.0) {
        long now = (long)floor(t);
        bool lost = t >= focusLost && t < focusBack;
        if (!lost) { unfocused = 0; unfocusedInput = false; continue; }
        if (now - change < 5) unfocusedInput = true;
        if (++unfocused < 2) continue;
        unfocused = 0;
        FocusLossIn in;
        in.input = unfocusedInput;
        in.blocked = reverse;
        in.carAside = true;
        in.warnings = warnings;
        in.driveModeDisplay = withFix && now - change < kDriveModeDisplayS;
        unfocusedInput = false;
        switch (focusLossAction(in)) {
        case FL_WAIT: ++r.waits; break;
        case FL_REHOLD: ++r.reholds; break;
        case FL_CAR_ASIDE: case FL_WARN_ASIDE: if (r.asideAt < 0) r.asideAt = (int)(t * 10); return r;
        }
    }
    return r;
}

// #466, the status poll's "iDrive left state 13 for its own screen" branch (serviceHold): the first poll arms, the
// second decides. From the reporter's log: 312.581 nbt-aad asks for its own Entertainment audio source
// (audioconn -b 0x1d0), 312.795 iDrive opens Media/Radio (context 20), 312.810 state 13 loses the focus, 313.911
// "car screen: iDrive left state 13 for its own screen with no driver input (vc 20): Android Auto steps aside".
// withFix = false is the rule before the fix (no own-audio-source input). screenStaysUp = a car screen that only
// happened to arrive then: event 52 does not close it.
struct OwnSourceResult { int reholds; int asideAt; };

static OwnSourceResult replayOwnSource(bool withFix, int screenLagMs, bool screenStaysUp) {
    OwnSourceResult r = { 0, -1 };
    const uint32_t buildMs = 312581;
    const uint32_t screenMs = (uint32_t)((int32_t)buildMs + screenLagMs);
    int polls = 0;
    bool tried = false;
    for (double t = 313.0; t < 340.0 && r.asideAt < 0; t += 1.0) {
        if (r.reholds > 0 && !screenStaysUp) break;       // event 52 taken: iDrive is back on state 13
        if (++polls < 2) continue;                        // s_carLeft: the 2nd poll decides
        polls = 0;
        // driverInputNow() is false here: overlay 1, no hard key, no driving-mode / DSC change.
        OwnSourceScreenIn in;
        in.known = true;
        in.lagMs = (int32_t)(screenMs - buildMs);
        in.tried = tried;
        if (withFix && ownSourceScreen(in)) { ++r.reholds; tried = true; continue; }
        r.asideAt = (int)(t * 10);
    }
    return r;
}

int main() {
    // 1. #400 mode 3 -> 7: change 1805.908, focus lost 1805.954, back on state 13 at 1813.946.
    {
        Result old = replay(1805.908, 1805.954, 1813.946, false, false);
        assert(old.asideAt >= 0);                       // what the reporter got: stepped aside, "Connected over Wi-Fi"
        assert(old.reholds >= 2);
        printf("before the fix: stepped aside at %.1f s after %d refused event 52s (as in the #400 log)\n",
               old.asideAt / 10.0, old.reholds);
        Result fix = replay(1805.908, 1805.954, 1813.946, false, true);
        assert(fix.asideAt < 0 && fix.reholds == 0 && fix.waits >= 3);
        printf("with the fix: waited %d checks, no step-aside, no event 52\n", fix.waits);
    }
    // 2. #400 mode 7 -> 3: change 1826.668, focus lost 1826.713, back 1834.688.
    {
        assert(replay(1826.668, 1826.713, 1834.688, false, false).asideAt >= 0);
        Result fix = replay(1826.668, 1826.713, 1834.688, false, true);
        assert(fix.asideAt < 0 && fix.reholds == 0);
        printf("mode 7 -> 3 OK\n");
    }
    // 3. Show iDrive warnings on: no event 52 at the display either (the overlay watch's 15 s guard already held).
    {
        Result fix = replay(1805.908, 1805.954, 1813.946, true, true);
        assert(fix.asideAt < 0 && fix.reholds == 0);
        printf("warnings on OK\n");
    }
    // 4. A screen that still holds the focus once the 15 s are over is a car screen again: stepped aside.
    {
        Result fix = replay(100.2, 100.3, 1e9, false, true, false, 140);
        assert(fix.asideAt >= 1150 && fix.asideAt < 1190);
        printf("still unfocused after 15 s: stepped aside at %.1f s\n", fix.asideAt / 10.0);
    }
    // 5. Reverse gear during the window: left to the camera logic, as before.
    {
        Result fix = replay(100.2, 100.3, 108.0, false, true, true);
        assert(fix.waits == 0 && fix.reholds >= 1 && fix.asideAt < 0);
        printf("reverse OK\n");
    }
    // 6. No driving-mode change: an OPTIONS panel with driver input is re-held, a car screen without it steps aside.
    {
        FocusLossIn in = { true, false, true, false, false };
        assert(focusLossAction(in) == FL_REHOLD);
        in.input = false;
        assert(focusLossAction(in) == FL_CAR_ASIDE);
        in.warnings = true;
        assert(focusLossAction(in) == FL_WARN_ASIDE);
        in.carAside = false; in.warnings = false;
        assert(focusLossAction(in) == FL_REHOLD);
        printf("rules without a driving-mode change unchanged\n");
    }
    // 7. #466: a screen 214 ms after our own audio source build. Before the fix Android Auto stepped aside (the
    //    driver's "Connected over Wi-Fi" after every Assistant answer); now state 13 goes back once and the car closes
    //    the screen by itself.
    {
        OwnSourceResult old = replayOwnSource(false, 214, true);
        assert(old.reholds == 0 && old.asideAt >= 0);
        printf("#466 before the fix: stepped aside at %.1f s\n", old.asideAt / 10.0);
        OwnSourceResult fix = replayOwnSource(true, 214, false);
        assert(fix.reholds == 1 && fix.asideAt < 0);
        printf("#466 with the fix: one event 52, no step-aside\n");
        // 'Note' (1796) 133 ms after the build: the same answer, not a popup.
        OwnSourceResult note = replayOwnSource(true, 133, false);
        assert(note.reholds == 1 && note.asideAt < 0);
        // iDrive reporting the screen a little before the recorded build time is clock jitter, not a car screen.
        OwnSourceResult early = replayOwnSource(true, -400, false);
        assert(early.reholds == 1 && early.asideAt < 0);
        printf("#466 note / jitter OK\n");
    }
    // 8. #466: the screen is still there after event 52 - a car screen that only arrived then (#68: Check Control).
    //    Re-held once, then the normal rules step aside, so a warning is never hidden for good.
    {
        OwnSourceResult stuck = replayOwnSource(true, 214, true);
        assert(stuck.reholds == 1 && stuck.asideAt >= 0);
        printf("#466 a screen that survives event 52: stepped aside at %.1f s after 1 re-hold\n", stuck.asideAt / 10.0);
    }
    // 9. #466: outside the window nothing changes - a screen long after the build (3 s) and one well before it (1 s).
    {
        OwnSourceResult late = replayOwnSource(true, 3000, true);
        assert(late.reholds == 0 && late.asideAt >= 0);
        OwnSourceResult before = replayOwnSource(true, -1000, true);
        assert(before.reholds == 0 && before.asideAt >= 0);
        // No build recorded (Bluetooth audio, older daemon): the old behaviour.
        OwnSourceScreenIn none = { false, 0, false };
        assert(!ownSourceScreen(none));
        printf("#466 outside the window / no build: unchanged\n");
    }
    // 10. State 13 opens only once our menu has been opened: asked for at most kTries times per iDrive screen.
    {
        MenuFirst m;
        assert(!m.opened());
        assert(m.onScreen(1695, 500));
        for (int i = 0; i < MenuFirst::kTries; ++i) {
            assert(m.next() == MenuFirst::ASK_MENU);
            m.asked(MenuFirst::ASK_MENU, 1000u + 1000u * i);
        }
        assert(m.next() == MenuFirst::ASK_NONE);
        assert(!m.onScreen(1695, 8000));     // only its widget changed
        assert(m.next() == MenuFirst::ASK_NONE);
        m.onScreen(3, 9000);                 // the popup closed
        assert(m.next() == MenuFirst::ASK_MENU);
        assert(m.onMenuFocus());             // the first focus notice of the menu
        assert(m.opened());
        assert(!m.onMenuFocus());
    }
    // 11. No focus notice: with a plugin state on screen after the menu was asked for, state 13 is tried; that it came
    //     up proves the menu has been open.
    {
        MenuFirst m;
        m.asked(MenuFirst::ASK_MENU, 1000);
        m.onScreen(50000, 1030);
        assert(!m.opened() && m.next() == MenuFirst::ASK_STATE);
        m.asked(MenuFirst::ASK_STATE, 2000);
        m.onScreen(50002, 2030);
        assert(m.opened());
        // A slow head unit: the state comes up after the next request.
        MenuFirst slow;
        slow.asked(MenuFirst::ASK_MENU, 1000);
        slow.onScreen(50000, 1900);
        slow.asked(MenuFirst::ASK_STATE, 2000);
        slow.asked(MenuFirst::ASK_MENU, 3000);
        MenuFirst popup = slow;
        popup.onScreen(50030, 3100, true);   // the app's popup in a call proves nothing
        assert(!popup.opened());
        slow.onScreen(50002, 3100);
        assert(slow.opened());
        MenuFirst wrap;                      // nowMs() wraps after 49 days
        wrap.asked(MenuFirst::ASK_STATE, 0xFFFFFFF0u);
        wrap.onScreen(50002, 10u);
        assert(wrap.opened());
    }
    // 12. Another plugin's screen is not our menu.
    {
        MenuFirst m;
        m.onScreen(1695, 500);
        m.asked(MenuFirst::ASK_MENU, 1000);
        m.onScreen(50009, 1500);             // the popup closed onto it right after the refused request
        assert(!m.opened() && m.next() == MenuFirst::ASK_STATE);
        m.asked(MenuFirst::ASK_STATE, 2000);
        assert(m.next() == MenuFirst::ASK_MENU);
        assert(!m.opened());
    }
    // 13. Android Auto coming on screen is a new attempt.
    {
        MenuFirst m;
        for (int i = 0; i < MenuFirst::kTries; ++i) m.asked(MenuFirst::ASK_MENU, 1000);
        assert(m.next() == MenuFirst::ASK_NONE);
        m.onAndroidAutoUp();
        assert(m.next() == MenuFirst::ASK_MENU);
        printf("menu before state 13 OK\n");
    }
    printf("[PASS] test_hold_rules\n");
    return 0;
}
