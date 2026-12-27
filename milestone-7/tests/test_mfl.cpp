// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the steering wheel's media keys (car/mfl.hpp): "fkt" and "fkt:value" bindings from the environment, the
// J29's roller sending 00/02 (and 01 the other way) on one function, edge detection (repeats are not presses) and
// that a periodic function never looks like a press.
#include "car/mfl.hpp"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

using namespace nbt::car;
using namespace nbt;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    const uint8_t zero[1] = { 0x00 };
    const uint8_t one[1] = { 0x01 };
    const uint8_t two[1] = { 0x02 };
    // The cluster list is on by default (v1.9.126) and brings the thumb-wheel press with it; the sections below
    // check the key bindings without it, the last one checks the default.
    setenv("NBT_KOMBI_LIST", "0", 1);

    // ---- defaults: the wheel's skip buttons (511) and the head unit's buttons (C07): 02 = next, 01 = previous
    {
        unsetenv("NBT_MFL_NEXT"); unsetenv("NBT_MFL_PREV"); unsetenv("NBT_MFL_PLAYPAUSE");
        MflConfig c = readMflConfig();
        CHECK(c.n == 4);
        CHECK(c.b[0].fkt == 0x511 && c.b[0].value == 0x02 && c.b[0].key == AAK_MEDIA_NEXT);
        CHECK(c.b[1].fkt == 0xC07 && c.b[1].value == 0x02 && c.b[1].key == AAK_MEDIA_NEXT);
        CHECK(c.b[2].fkt == 0x511 && c.b[2].value == 0x01 && c.b[2].key == AAK_MEDIA_PREVIOUS);
        CHECK(c.b[3].fkt == 0xC07 && c.b[3].value == 0x01 && c.b[3].key == AAK_MEDIA_PREVIOUS);
    }

    // ---- the head unit's buttons, as the car logged them: 01 00 02 00 = previous, then next
    {
        MflConfig c = readMflConfig();
        c.log = false;
        MflDecoder d;
        d.setConfig(c);
        MflEvent ev[kMflBindings * 2];
        CHECK(d.feed(0xC07, 0xC, zero, 1, ev, kMflBindings * 2) == 0);
        int n = d.feed(0xC07, 0xC, one, 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].down == 1 && ev[0].keycode == AAK_MEDIA_PREVIOUS && !strcmp(ev[0].what, "MFL_PREV"));
        n = d.feed(0xC07, 0xC, zero, 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].down == 0 && ev[0].keycode == AAK_MEDIA_PREVIOUS);
        n = d.feed(0xC07, 0xC, two, 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].down == 1 && ev[0].keycode == AAK_MEDIA_NEXT && !strcmp(ev[0].what, "MFL_NEXT"));
        n = d.feed(0xC07, 0xC, zero, 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].down == 0 && ev[0].keycode == AAK_MEDIA_NEXT);
    }

    // ---- the roller: 00 -> 02 -> 00 -> 02 ... is one press per detent, and 01 is the other direction
    {
        MflConfig c = readMflConfig();
        c.log = false;
        MflDecoder d;
        d.setConfig(c);
        MflEvent ev[kMflBindings * 2];

        int n = d.feed(0x511, 0xC, two, 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].down == 1 && ev[0].keycode == AAK_MEDIA_NEXT && !strcmp(ev[0].what, "MFL_NEXT"));
        CHECK(d.feed(0x511, 0xC, two, 1, ev, kMflBindings * 2) == 0);      // held: not a second press
        n = d.feed(0x511, 0xC, zero, 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].down == 0 && ev[0].keycode == AAK_MEDIA_NEXT);
        CHECK(d.feed(0x511, 0xC, zero, 1, ev, kMflBindings * 2) == 0);
        n = d.feed(0x511, 0xC, two, 1, ev, kMflBindings * 2);              // second detent
        CHECK(n == 1 && ev[0].down == 1);

        // the other direction on the same function
        d.feed(0x511, 0xC, zero, 1, ev, kMflBindings * 2);
        n = d.feed(0x511, 0xC, one, 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].down == 1 && ev[0].keycode == AAK_MEDIA_PREVIOUS && !strcmp(ev[0].what, "MFL_PREV"));
        n = d.feed(0x511, 0xC, zero, 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].down == 0 && ev[0].keycode == AAK_MEDIA_PREVIOUS);

        // a value nobody mapped (03) neither presses nor releases anything
        CHECK(d.feed(0x511, 0xC, (const uint8_t*)"\x03", 1, ev, kMflBindings * 2) == 0);
    }

    // ---- "fkt" without a value: any change away from 0 is a press (the voice-style 01/00 pair)
    {
        setenv("NBT_MFL_NEXT", "C31", 1);
        setenv("NBT_MFL_PREV", "", 1);
        setenv("NBT_MFL_LOG", "0", 1);
        MflConfig c = readMflConfig();
        CHECK(c.n == 1 && c.b[0].fkt == 0xC31 && c.b[0].value < 0 && c.b[0].key == AAK_MEDIA_NEXT);
        MflDecoder d;
        d.setConfig(c);
        MflEvent ev[kMflBindings * 2];
        int n = d.feed(0xC31, 0xC, one, 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].down == 1 && ev[0].keycode == AAK_MEDIA_NEXT);
        n = d.feed(0xC31, 0xC, (const uint8_t*)"\x7f", 1, ev, kMflBindings * 2);
        CHECK(n == 0);                                                   // already down
        n = d.feed(0xC31, 0xC, zero, 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].down == 0);
        n = d.feed(0xC31, 0xC, (const uint8_t*)"\x7f", 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].down == 1);                                 // 7f works as a press code
    }

    // ---- lists, several bindings per key, and the play/pause line
    {
        setenv("NBT_MFL_NEXT", "511:2,C31", 1);
        setenv("NBT_MFL_PREV", "511:1", 1);
        setenv("NBT_MFL_PLAYPAUSE", "513", 1);
        MflConfig c = readMflConfig();
        CHECK(c.n == 4);
        CHECK(c.b[0].fkt == 0x511 && c.b[0].value == 2 && c.b[1].fkt == 0xC31 && c.b[1].value < 0);
        CHECK(c.b[2].fkt == 0x511 && c.b[2].value == 1 && c.b[2].key == AAK_MEDIA_PREVIOUS);
        CHECK(c.b[3].fkt == 0x513 && c.b[3].key == AAK_MEDIA_PLAY_PAUSE);
        MflDecoder d;
        d.setConfig(c);
        MflEvent ev[kMflBindings * 2];
        int n = d.feed(0x513, 0xC, one, 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].keycode == AAK_MEDIA_PLAY_PAUSE && !strcmp(ev[0].what, "MFL_PLAYPAUSE"));
        n = d.feed(0xC31, 0xC, one, 1, ev, kMflBindings * 2);
        CHECK(n == 1 && ev[0].keycode == AAK_MEDIA_NEXT && !strcmp(ev[0].what, "MFL_NEXT"));
    }

    // ---- a periodic function that repeats one value must never look like a press
    {
        MflConfig c;
        mflParseBindings("401", c.b, kMflBindings, &c.n, AAK_MEDIA_NEXT, "MFL_NEXT");
        c.log = false;
        MflDecoder d;
        d.setConfig(c);
        MflEvent ev[kMflBindings * 2];
        const uint8_t v[4] = { 0x00, 0x00, 0x00, 0x01 };
        int total = 0;
        for (int i = 0; i < 50; ++i) total += d.feed(0x401, 0xC, v, 4, ev, kMflBindings * 2);
        CHECK(total == 0);                                               // first byte is always 0
    }

    // ---- junk in the environment maps nothing rather than fkt 0
    {
        setenv("NBT_MFL_NEXT", "zz", 1);        // replaces next; prev (511:1 from above) and play/pause stay
        MflConfig j = readMflConfig();
        CHECK(j.n == 2 && j.b[0].key == AAK_MEDIA_PREVIOUS && j.b[1].key == AAK_MEDIA_PLAY_PAUSE);
        setenv("NBT_MFL_NEXT", "0", 1);
        CHECK(readMflConfig().n == 2);
        setenv("NBT_MFL_NEXT", "", 1);
        CHECK(readMflConfig().n == 2);
        unsetenv("NBT_MFL_NEXT"); unsetenv("NBT_MFL_PREV"); unsetenv("NBT_MFL_PLAYPAUSE");
    }

    // ---- the thumb-wheel press exists only with the cluster track title on, and the rotation is never a key
    {
        unsetenv("NBT_KOMBI_TRACKS_PRESS");
        setenv("NBT_KOMBI_TRACKS", "1", 1);
        MflConfig c = readMflConfig();
        CHECK(c.n == 5);
        CHECK(c.b[4].fkt == 0xC31 && c.b[4].value < 0 && c.b[4].key == kMflWheelKey && !strcmp(c.b[4].what, "MFL_WHEEL"));
        MflDecoder d;
        d.setConfig(c);
        MflEvent ev[2];
        const uint8_t notch[1] = { 0x7e };
        const uint8_t rest[1] = { 0x7f };
        CHECK(d.feed(0xC31, 0xC, zero, 1, ev, 2) == 0);
        CHECK(d.feed(0xC31, 0xC, one, 1, ev, 2) == 1 && ev[0].down == 1 && ev[0].keycode == kMflWheelKey &&
              !strcmp(ev[0].what, "MFL_WHEEL"));
        CHECK(d.feed(0xC31, 0xC, one, 1, ev, 2) == 0);          // held: one press
        CHECK(d.feed(0xC31, 0xC, zero, 1, ev, 2) == 1 && ev[0].down == 0);
        CHECK(d.feed(0xC30, 0xC, rest, 1, ev, 2) == 0);
        CHECK(d.feed(0xC30, 0xC, notch, 1, ev, 2) == 0);        // turning the wheel sends nothing
        CHECK(d.feed(0xC30, 0xC, rest, 1, ev, 2) == 0);
        CHECK(d.feed(0x511, 0xC, two, 1, ev, 2) == 1 && ev[0].keycode == AAK_MEDIA_NEXT);   // the skip buttons as before

        d.reset();
        const uint8_t opposite[1] = { 0x80 };
        CHECK(d.feed(0xC30, 0xC, notch, 1, ev, 2, 100) == 0);
        CHECK(d.feed(0xC30, 0xC, rest, 1, ev, 2, 110) == 0);
        CHECK(d.feed(0xC31, 0xC, one, 1, ev, 2, 120) == 1 && ev[0].turn == -1);
        CHECK(d.feed(0xC31, 0xC, one, 1, ev, 2, 121) == 0);
        CHECK(d.feed(0xC31, 0xC, zero, 1, ev, 2, 130) == 1 && ev[0].turn == 0);
        CHECK(d.feed(0xC31, 0xC, one, 1, ev, 2, 140) == 1 && ev[0].turn == 0);  // consumed
        d.feed(0xC31, 0xC, zero, 1, ev, 2, 150);
        CHECK(d.feed(0xC30, 0xC, opposite, 1, ev, 2, 200) == 0);
        CHECK(d.feed(0xC31, 0xC, one, 1, ev, 2, 300) == 1 && ev[0].turn == 1);
        d.feed(0xC31, 0xC, zero, 1, ev, 2, 310);
        d.feed(0xC30, 0xC, notch, 1, ev, 2, 400);
        d.feed(0xC30, 0xC, notch, 1, ev, 2, 2400);  // a repeat does not refresh the turn
        CHECK(d.feed(0xC31, 0xC, one, 1, ev, 2, 2401) == 1 && ev[0].turn == 0);
        d.feed(0xC30, 0xC, opposite, 1, ev, 2, 2500);
        d.reset();
        CHECK(d.feed(0xC31, 0xC, one, 1, ev, 2, 2510) == 1 && ev[0].turn == 0);  // link reset
        setenv("NBT_KOMBI_TRACKS_PRESS", "0", 1);
        CHECK(readMflConfig().n == 4);
        setenv("NBT_KOMBI_TRACKS_PRESS", "C40:1", 1);
        c = readMflConfig();
        CHECK(c.n == 5 && c.b[4].fkt == 0xC40 && c.b[4].value == 1 && c.b[4].key == kMflWheelKey);
        unsetenv("NBT_KOMBI_TRACKS_PRESS");
        setenv("NBT_KOMBI_TRACKS", "0", 1);
        CHECK(readMflConfig().n == 4);
        unsetenv("NBT_KOMBI_TRACKS");
        CHECK(readMflConfig().n == 4);
    }

    // ---- NBT_KOMBI_LIST unset: the cluster list is on by default, so the thumb-wheel press is bound; =0 drops it
    {
        unsetenv("NBT_KOMBI_TRACKS"); unsetenv("NBT_KOMBI_TRACKS_PRESS"); unsetenv("NBT_KOMBI_LIST");
        CHECK(kombiListEnabled());
        MflConfig c = readMflConfig();
        CHECK(c.n == 5 && c.b[4].fkt == 0xC31 && c.b[4].key == kMflWheelKey);
        setenv("NBT_KOMBI_LIST", "1", 1);
        CHECK(kombiListEnabled() && readMflConfig().n == 5);
        setenv("NBT_KOMBI_LIST", "0", 1);
        CHECK(!kombiListEnabled() && readMflConfig().n == 4);
        unsetenv("NBT_KOMBI_LIST");
    }
    // ---- F-series list (NBT_F_KOMBI_LIST, cluster/f_kombi_list.hpp): the press is bound whenever the list can run (an
    // Android Auto audio mode, not turned off), even with the track-title setting off, so its pop-up's press arrives.
    {
        unsetenv("NBT_KOMBI_TRACKS_PRESS"); setenv("NBT_KOMBI_LIST", "0", 1);
        setenv("NBT_KOMBI_TRACKS", "0", 1);
        unsetenv("NBT_F_KOMBI_LIST");
        setenv("NBT_AUDIO_MODE", "bt", 1);
        CHECK(readMflConfig().n == 4);                         // Bluetooth audio: the list never runs
        setenv("NBT_AUDIO_MODE", "browser", 1);
        MflConfig c = readMflConfig();
        CHECK(c.n == 5 && c.b[4].fkt == 0xC31 && c.b[4].key == kMflWheelKey);   // auto, browser
        setenv("NBT_AUDIO_MODE", "a2i", 1);
        CHECK(readMflConfig().n == 5);                         // auto, a2i
        setenv("NBT_F_KOMBI_LIST", "0", 1);
        CHECK(readMflConfig().n == 4);                         // turned off
        unsetenv("NBT_F_KOMBI_LIST"); unsetenv("NBT_AUDIO_MODE"); unsetenv("NBT_KOMBI_TRACKS");
    }
    // #431: without NBT_KOMBI_LIST the list is on for a J29 Supra only (Toyota head unit and profile j29); a BMW with no
    // NBT_CLUSTER also reports "j29", so the make decides. An explicit value always wins and is left alone.
    {
        CHECK(kombiListDefault(true, "j29"));
        CHECK(!kombiListDefault(false, "j29"));
        CHECK(!kombiListDefault(true, "6wa") && !kombiListDefault(false, "6wb") && !kombiListDefault(true, NULL));
        bool fromEnv = true;
        unsetenv("NBT_KOMBI_LIST");
        CHECK(!applyKombiListDefault(false, "j29", &fromEnv) && !fromEnv && !kombiListEnabled());
        CHECK(readMflConfig().n == 4);                         // a BMW keeps the thumb-wheel press for #299 / 6wa-f15
        unsetenv("NBT_KOMBI_LIST");
        CHECK(applyKombiListDefault(true, "j29", &fromEnv) && !fromEnv && kombiListEnabled());
        CHECK(readMflConfig().n == 5);
        setenv("NBT_KOMBI_LIST", "1", 1);
        CHECK(applyKombiListDefault(false, "6wb", &fromEnv) && fromEnv);     // asked for on a BMW: on
        setenv("NBT_KOMBI_LIST", "0", 1);
        CHECK(!applyKombiListDefault(true, "j29", &fromEnv) && fromEnv);     // asked off on the Supra: off
        setenv("NBT_KOMBI_LIST", "junk", 1);
        CHECK(!applyKombiListDefault(false, "j29", &fromEnv) && !fromEnv && !kombiListEnabled());
        unsetenv("NBT_KOMBI_LIST");
    }
    // #472: the HUD profile BMW G-series (g30) has an Ethernet KOMBI, so the list is on by default whatever the make
    // says; nbt-aad.env still wins. "j29" from an unset profile still needs the Toyota head unit.
    {
        CHECK(kombiListDefault(false, "g30") && kombiListDefault(true, "g30"));
        CHECK(!kombiListDefault(false, "G30") && !kombiListDefault(false, "g3") && !kombiListDefault(false, ""));
        bool fromEnv = true;
        unsetenv("NBT_KOMBI_LIST");
        CHECK(applyKombiListDefault(false, "g30", &fromEnv) && !fromEnv && kombiListEnabled());
        CHECK(readMflConfig().n == 5);                         // the thumb-wheel press is bound for the list
        setenv("NBT_KOMBI_LIST", "0", 1);
        CHECK(!applyKombiListDefault(false, "g30", &fromEnv) && fromEnv && !kombiListEnabled());
        CHECK(readMflConfig().n == 4);
        unsetenv("NBT_KOMBI_LIST");
    }

    if (fails) { printf("%d check(s) failed\n", fails); return 1; }
    printf("test_mfl: all checks passed\n");
    return 0;
}
