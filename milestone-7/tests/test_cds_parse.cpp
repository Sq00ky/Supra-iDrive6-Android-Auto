// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for rhmiapp/cds_parse.hpp with the callStatus texts from the car (nbt-aad-app-8.log, 2026-10-28).
#include "../rhmiapp/cds_parse.hpp"
#include <assert.h>
#include <stdio.h>

static void testUtf8() {
    const unsigned short a[] = {'A', 0xE4, 0x20AC, 0x09, 0};
    assert(nbt::cdsUtf8(a) == "A\xC3\xA4\xE2\x82\xAC ");
    const unsigned short s[] = {0xD83D, 0xDE00, 'x', 0};
    assert(nbt::cdsUtf8(s) == "??x");
    assert(nbt::cdsUtf8(NULL) == "");
}

// A value without its closing quote / NUL stops at kCdsMaxChars instead of running off the record (defence in depth).
static void testCaps() {
    unsigned short wide[nbt::kCdsMaxChars + 64];
    for (size_t i = 0; i < sizeof wide / sizeof wide[0]; ++i) wide[i] = 'a';
    assert(nbt::cdsUtf8(wide) == std::string(nbt::kCdsMaxChars, 'a'));
    assert(nbt::cdsUtf8(wide, 8) == "aaaaaaaa");
    const std::string json = "{\"title\":\"" + std::string(nbt::kCdsMaxChars + 100, 'x') + "\"}";
    assert(nbt::cdsStrField(json.c_str(), "title") == std::string(nbt::kCdsMaxChars, 'x'));
    const std::string open = "{\"title\":\"" + std::string(nbt::kCdsMaxChars + 100, 'y');   // no closing quote
    assert(nbt::cdsStrField(open.c_str(), "title") == std::string(nbt::kCdsMaxChars, 'y'));
}

static void testStrFieldEscapes() {
    const char* j = "{\"title\":\"Song \\\"One\\\"\",\"artist\":\"A\\\\B\"}";
    assert(nbt::cdsStrField(j, "title") == "Song \"One\"");
    assert(nbt::cdsStrField(j, "artist") == "A\\B");
    assert(nbt::cdsStrField("{\"a\":\"x\\/y\"}", "a") == "x/y");
}

static void testStrFieldMissing() {
    assert(nbt::cdsStrField("{\"trackID\":15}", "trackID") == "");
    assert(nbt::cdsStrField("{}", "title") == "");
    assert(nbt::cdsStrField(NULL, "title") == "");
    assert(nbt::cdsStrField("{\"albumTitle\":\"x\"}", "title") == "");
    // a value equal to the key name is not the key
    assert(nbt::cdsStrField("{\"title\":\"artist\",\"artist\":\"X\"}", "artist") == "X");
    assert(nbt::cdsIntField("{\"name\":\"id\",\"id\":4}", "id", -1) == 4);
}

static void testCarLayouts() {
    const char* meta =
        "{\"statusMetaInfo\":{\"sourceName\":\"DAB\",\"title\":\"Song One\",\"album\":\"\","
        "\"artist\":\"Artist A & Artist B\",\"albumObjID\":\"\",\"artistObjID\":\"\",\"genre\":\"\","
        "\"stationName\":\"Testfunk Radio\"}}";
    assert(nbt::cdsStrField(meta, "sourceName") == "DAB");
    assert(nbt::cdsStrField(meta, "stationName") == "Testfunk Radio");
    assert(nbt::cdsStrField(meta, "title") == "Song One");
    assert(nbt::cdsStrField(meta, "artist") == "Artist A & Artist B");
    assert(nbt::cdsStrField(meta, "album") == "");
    const char* cur =
        "{\"statusCurrentSource\":{\"sourceName\":\"DAB\",\"mediaInfo\":\"\",\"playBackState\":\"PLAY\","
        "\"trackID\":15,\"objID\":\"53249\",\"currentChapter\":-1}}";
    assert(nbt::cdsStrField(cur, "playBackState") == "PLAY");
    assert(nbt::cdsStrField(cur, "objID") == "53249");
    assert(nbt::cdsStrField(cur, "sourceName") == "DAB");
    assert(nbt::cdsStrField(cur, "mediaInfo") == "");
    assert(nbt::cdsStrField(cur, "trackID") == "");

    // the order the car delivered them on subscribing: meta first
    nbt::CdsTunerMerge m;
    nbt::cdsTunerMeta(m, meta);
    nbt::cdsTunerSource(m, cur);
    const nbt::CdsTuner t = m.current();
    assert(t.src == "DAB" && t.play == "PLAY" && t.sid == 53249u);
    assert(t.station == "Testfunk Radio" && t.title == "Song One" && t.artist == "Artist A & Artist B");
}

int main() {
    // line 0 during a call, then idle
    assert(nbt::cdsCallActive("{\"callStatus\":{\"id\":0,\"state\":3}}"));
    assert(nbt::cdsCallActive("{\"callStatus\":{\"id\":0,\"state\":2}}"));
    assert(!nbt::cdsCallActive("{\"callStatus\":{\"id\":0,\"state\":0}}"));
    // line 1 idle: the old parser read the id (1) and kept the app in "call in progress" forever
    assert(!nbt::cdsCallActive("{\"callStatus\":{\"id\":1,\"state\":0}}"));
    assert(nbt::cdsCallActive("{\"callStatus\":{\"id\":1,\"state\":1}}"));
    // unknown layout -> no call
    assert(!nbt::cdsCallActive("{\"callStatus\":{\"id\":1}}"));
    assert(!nbt::cdsCallActive(""));
    assert(!nbt::cdsCallActive(0));
    assert(nbt::cdsIntField("{\"callStatus\":{\"id\":1,\"state\":0}}", "id", -1) == 1);
    assert(nbt::cdsIntField("{\"a\": 7}", "a", -1) == 7);
    assert(nbt::cdsIntField("{\"a\":x}", "a", -1) == -1);
    // vehicle.dayNightChangeOver (libhmiremoting format '{"dayNightChangeOver":%u}')
    assert(nbt::cdsIntField("{\"dayNightChangeOver\":2}", "dayNightChangeOver", -1) == 2);
    assert(nbt::cdsIntField("{\"dayNightChangeOver\":1}", "dayNightChangeOver", -1) == 1);
    assert(nbt::cdsIntField("{}", "dayNightChangeOver", -1) == -1);
    testUtf8();
    testCaps();
    testStrFieldEscapes();
    testStrFieldMissing();
    testCarLayouts();
    printf("test_cds_parse OK\n");
    return 0;
}
