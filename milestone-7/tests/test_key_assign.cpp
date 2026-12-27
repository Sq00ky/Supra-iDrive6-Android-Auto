// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the Controller buttons page logic (car/key_assign.hpp, #474) and how its file reaches the decoder
// (car/ccs_config.hpp applyKeyFile: nbt-aad.env still wins).
#include "car/key_assign.hpp"
#include "car/ccs_config.hpp"
#include "car/ccs_decoder.hpp"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

using namespace nbt;
using namespace nbt::keys;

static void noEnv() {
    for (int s = 0; s < car::CCS_SLOTS; ++s) {
        char name[32];
        snprintf(name, sizeof(name), "NBT_KEY_%s", car::CcsDecoder::slotName(s));
        unsetenv(name);
    }
}

int main() {
    // Same slots and defaults as the decoder nbt-aad uses.
    assert((int)kSlots == (int)car::CCS_SLOTS);
    {
        car::CcsDecoder d;
        for (int s = 0; s < kSlots; ++s) {
            assert(!strcmp(slotName(s), car::CcsDecoder::slotName(s)));
            assert(defaultKey(s) == d.slotKey(s));
        }
    }
    assert(!assignable(slotByName("MENU")) && !assignable(slotByName("BACK")));
    assert(assignable(slotByName("OPTIONS")) && assignable(slotByName("MAP")));
    assert(!strcmp(buttonLabel(slotByName("OPTIONS")), "OPTION"));
    for (int f = 0; f < kFunctions; ++f) assert(functionOf(functionKey(f)) == f);
    assert(functionKey(kFunctions - 1) == 0);                       // the last row: iDrive only
    assert(functionOf(AAK_HOME) < 0 && functionOf(AAK_BACK) < 0);

    // File: only assignable buttons and page functions survive; base 0 numbers; any line ending.
    {
        Map m;
        parse("COM=65537\r\nMAP=5\nMENU=5\nBACK=5\nNAV=3\nFOO=5\nOPTIONS=0x55\nMEDIA=\n", m);
        assert(m.set[slotByName("COM")] && m.key[slotByName("COM")] == AAK_MEDIA);
        assert(m.set[slotByName("MAP")] && m.key[slotByName("MAP")] == AAK_CALL);
        assert(m.set[slotByName("OPTIONS")] && m.key[slotByName("OPTIONS")] == AAK_MEDIA_PLAY_PAUSE);
        assert(!m.set[slotByName("MENU")] && !m.set[slotByName("BACK")]);
        assert(!m.set[slotByName("NAV")]);                           // HOME is not a page function
        assert(!m.set[slotByName("MEDIA")]);                         // empty value
        Map back;
        parse(format(m).c_str(), back);
        assert(format(back) == format(m) && format(m) == "OPTIONS=85\nCOM=65537\nMAP=5\n");
        parse(NULL, back);
        assert(back.empty());
    }
    // put(): the default is no entry, so a file never lists what the button already does.
    {
        Map m;
        put(m, slotByName("MAP"), AAK_CALL);
        assert(m.set[slotByName("MAP")]);
        put(m, slotByName("MAP"), AAK_NAVIGATION);
        assert(!m.set[slotByName("MAP")] && m.empty());
        put(m, slotByName("OPTIONS"), 0);
        assert(m.empty());
    }
    // nbt-aad.env > file > default; the page's "buttons now" line.
    {
        Map file, env;
        uint32_t e[kSlots];
        effective(file, env, e);
        assert(buttonsFor(AAK_CALL, e) == "COM" && buttonsFor(AAK_NAVIGATION, e) == "NAV, MAP");
        assert(buttonsFor(AAK_MEDIA_NEXT, e) == "-" && buttonsFor(0, e) == "OPTION");
        put(file, slotByName("MAP"), AAK_CALL);
        effective(file, env, e);
        assert(buttonsFor(AAK_CALL, e) == "COM, MAP" && buttonsFor(AAK_NAVIGATION, e) == "NAV");
        env.set[slotByName("MAP")] = true;
        env.key[slotByName("MAP")] = AAK_MEDIA;                      // NBT_KEY_MAP wins over the page
        effective(file, env, e);
        assert(e[slotByName("MAP")] == AAK_MEDIA && buttonsFor(AAK_CALL, e) == "COM");
    }
    // Layouts. ID4 (#474): top right MAP -> COM's call, bottom left COM -> MEDIA; the rest as they are.
    {
        Map m, none;
        uint32_t e[kSlots];
        presetMap(kStandard, m);
        assert(m.empty());
        effective(m, none, e);
        assert(presetOf(e) == kStandard);
        presetMap(kId4, m);
        assert(format(m) == "COM=65537\nMAP=5\n");
        effective(m, none, e);
        assert(presetOf(e) == kId4);
        assert(e[slotByName("MENU")] == AAK_HOME && e[slotByName("BACK")] == AAK_BACK && e[slotByName("NAV")] == AAK_NAVIGATION);
        put(m, slotByName("OPTIONS"), AAK_MEDIA_NEXT);
        effective(m, none, e);
        assert(presetOf(e) == kCustom);
    }
    // Requests, decisions, answers.
    {
        uint32_t k = 1;
        assert(parseRequest("5\n", k) && k == AAK_CALL);
        assert(parseRequest("0", k) && k == 0);                     // iDrive only
        assert(!parseRequest("3", k) && !parseRequest("", k) && !parseRequest("x", k) && !parseRequest(NULL, k));
        assert(decide(false, slotByName("COM"), false) == kLearnNone);    // stale or no request: the press is normal
        assert(decide(true, slotByName("BACK"), false) == kLearnCancel);
        assert(decide(true, slotByName("MENU"), true) == kLearnCancel);
        assert(decide(true, slotByName("COM"), true) == kLearnEnv);
        assert(decide(true, slotByName("OPTIONS"), false) == kLearnAssign);
        assert(decide(true, -1, false) == kLearnNone);
        assert(fresh(100, 100) && fresh(100, 103) && !fresh(100, 104) && fresh(103, 100) && !fresh(104, 100));
        Done d;
        assert(parseDone(doneText(kLearnAssign, slotByName("MAP"), AAK_CALL).c_str(), d));
        assert(d.what == kLearnAssign && d.slot == slotByName("MAP") && d.key == AAK_CALL);
        assert(parseDone(doneText(kLearnCancel, slotByName("BACK"), 5).c_str(), d) && d.what == kLearnCancel);
        assert(parseDone("env COM 65537", d) && d.what == kLearnEnv && d.slot == slotByName("COM"));
        assert(!parseDone("nonsense COM 5", d) && !parseDone("assign FOO 5", d) && !parseDone("", d));
    }
    // The page's file reaches the decoder for the buttons nbt-aad.env leaves alone.
    {
        noEnv();
        setenv("NBT_KEY_COM", "0", 1);                               // env: COM stays with iDrive
        car::CcsConfig c = car::readCcsConfig();
        assert(c.slotEnv[slotByName("COM")] && !c.slotEnv[slotByName("MAP")]);
        assert(car::applyKeyFile(c, "COM=65537\nMAP=5\n") == 1);    // MAP from the file, COM refused (env)
        car::CcsDecoder d;
        car::applyCcsConfig(c, d);
        assert(d.slotKey(slotByName("MAP")) == AAK_CALL);
        assert(d.slotKey(slotByName("COM")) == 0);
        assert(d.slotKey(slotByName("NAV")) == AAK_NAVIGATION);
        noEnv();
        car::CcsConfig plain = car::readCcsConfig();
        assert(car::applyKeyFile(plain, NULL) == 0 && car::applyKeyFile(plain, "") == 0);
        for (int s = 0; s < kSlots; ++s) assert(!plain.slotSet[s]);
    }
    printf("[PASS] test_key_assign\n");
    return 0;
}
