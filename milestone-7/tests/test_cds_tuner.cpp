// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for radio/cds_tuner.hpp: the tuner record and the merge of the two iDrive properties.
#include "../src/radio/cds_tuner.hpp"
#include <assert.h>
#include <stdio.h>

static std::string repeat(const char* s, int n) {
    std::string r;
    for (int i = 0; i < n; i++) r += s;
    return r;
}

// A cut record: filled up to the limit, ends with '\n', only whole UTF-8 sequences.
static void checkCutRecord(const std::string& rec) {
    assert(rec.size() <= (size_t)nbt::kCdsTunerRecordMax && rec.size() > (size_t)nbt::kCdsTunerRecordMax - 4);
    assert(rec[rec.size() - 1] == '\n');
    for (size_t i = 0; i < rec.size();) {
        const unsigned char c = rec[i];
        const size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 0;
        assert(len && i + len <= rec.size());
        for (size_t k = 1; k < len; k++) assert(((unsigned char)rec[i + k] & 0xC0) == 0x80);
        i += len;
    }
}

static void testRecordRoundTrip() {
    nbt::CdsTuner t;
    t.src = "DAB";
    t.play = "PLAY";
    t.sid = 0xD001;
    t.station = "Testfunk Radio";
    t.title = "Song One";
    t.artist = "Artist A & B";
    const std::string r = nbt::cdsTunerRecord(t);
    assert(r == "tuner\nsrc=DAB\nplay=PLAY\nsid=53249\nstation=Testfunk Radio\ntitle=Song One\nartist=Artist A & B\n");
    nbt::CdsTuner o;
    assert(nbt::parseCdsTunerRecord(r.c_str(), o));
    assert(o.src == "DAB" && o.play == "PLAY" && o.sid == 53249);
    assert(o.station == "Testfunk Radio" && o.title == "Song One" && o.artist == "Artist A & B");
}

static void testRecordSanitizes() {
    nbt::CdsTuner t;
    t.station = "Test\nfunk\tX";
    const std::string r = nbt::cdsTunerRecord(t);
    assert(r.find("station=Test funk X\n") != std::string::npos);
}

static void testRecordCutsArtistThenTitle() {
    nbt::CdsTuner t;
    t.src = "DAB";
    t.play = "PLAY";
    t.sid = 0xD001;
    t.station = "Testfunk Radio";
    t.title = "Song One";
    t.artist = repeat("\xC3\xA4", 400);
    std::string r = nbt::cdsTunerRecord(t);
    assert(r.find("title=Song One\n") != std::string::npos);
    checkCutRecord(r);

    t.title = repeat("\xC3\xA4", 400);
    r = nbt::cdsTunerRecord(t);
    assert(r.find("station=Testfunk Radio\n") != std::string::npos);
    assert(r.find("title=\xC3\xA4") != std::string::npos);
    assert(r.find("artist=\n") != std::string::npos);
    checkCutRecord(r);

    t.title = "Song One";
    for (int odd = 0; odd < 3; odd++) {   // 3-byte characters, each cut position within a sequence
        t.artist = std::string(odd, 'x') + repeat("\xE2\x82\xAC", 200);
        checkCutRecord(nbt::cdsTunerRecord(t));
    }
}

static void testParse() {
    nbt::CdsTuner c;
    assert(!nbt::parseCdsTunerRecord("gear 2", c));
    assert(nbt::parseCdsTunerRecord("tuner\nsrc=FM\nfoo=bar\n", c));
    assert(c.src == "FM" && c.sid == 0 && c.station == "");
}

static void testSidFromObjId() {
    assert(nbt::cdsSidFromObjId("53249") == 53249u);
    assert(nbt::cdsSidFromObjId("") == 0u);
    assert(nbt::cdsSidFromObjId("-1") == 0u);
    assert(nbt::cdsSidFromObjId("0") == 0u);
    assert(nbt::cdsSidFromObjId("12a") == 0u);
}

static void checkFull(const nbt::CdsTunerMerge& m) {
    const nbt::CdsTuner c = m.current();
    assert(c.src == "DAB" && c.play == "PLAY" && c.sid == 53249u);
    assert(c.station == "Testfunk Radio" && c.title == "Song One" && c.artist == "Artist");
}

static void testMergeStartMetaFirst() {
    nbt::CdsTunerMerge m;
    m.meta("DAB", "Testfunk Radio", "Song One", "Artist");
    m.source("DAB", "PLAY", "53249");
    checkFull(m);
}

static void testMergeStartSourceFirst() {
    nbt::CdsTunerMerge m;
    m.source("DAB", "PLAY", "53249");
    m.meta("DAB", "Testfunk Radio", "Song One", "Artist");
    checkFull(m);
}

// statusCurrentSource also changes with play state or track: the same station keeps its meta.
static void testMergeSameSourceKeepsMeta() {
    nbt::CdsTunerMerge m;
    m.source("DAB", "", "53249");
    m.meta("DAB", "Testfunk Radio", "Song One", "Artist");
    m.source("DAB", "PLAY", "53249");
    checkFull(m);
}

static void testMergeStationChange() {
    nbt::CdsTunerMerge m;
    m.source("DAB", "PLAY", "53249");
    m.meta("DAB", "Testfunk Radio", "Song One", "Artist");
    m.source("DAB", "PLAY", "53250");
    nbt::CdsTuner c = m.current();
    assert(c.sid == 53250u && c.station == "" && c.title == "" && c.artist == "");
    m.meta("DAB", "", "", "");
    c = m.current();
    assert(c.station == "" && c.title == "" && c.artist == "");
    m.meta("DAB", "Zweitfunk", "", "");
    assert(m.current().station == "Zweitfunk");
}

static void testMergeToBluetooth() {
    nbt::CdsTunerMerge m;
    m.source("DAB", "PLAY", "53249");
    m.meta("DAB", "Testfunk Radio", "Song One", "Artist");
    m.meta("DAB", "", "", "");
    m.source("", "", "");
    nbt::CdsTuner c = m.current();
    assert(c.src == "" && c.sid == 0u && c.station == "" && c.title == "" && c.artist == "");
    m.source("DAB", "PLAY", "53249");
    assert(m.current().station == "");
    m.meta("DAB", "Testfunk Radio", "", "");
    assert(m.current().station == "Testfunk Radio");
}

static void testMergeMetaOtherSource() {
    nbt::CdsTunerMerge m;
    m.source("DAB", "PLAY", "53249");
    m.meta("FM", "PS", "", "");
    const nbt::CdsTuner c = m.current();
    assert(c.station == "" && c.title == "" && c.artist == "");
}

static void testFmCarriesNoTexts() {
    nbt::CdsTunerMerge m;
    m.source("FM", "PLAY", "-1");
    m.meta("FM", "PS frag", "", "");
    const nbt::CdsTuner a = m.current();
    assert(a.src == "FM" && a.station == "" && a.title == "" && a.artist == "");
    m.meta("FM", "PS other", "", "");
    const nbt::CdsTuner b = m.current();
    assert(b.station == "" && b.title == "" && b.artist == "");
    assert(nbt::cdsTunerRecord(a) == nbt::cdsTunerRecord(b));
}

static void testHasSource() {
    nbt::CdsTunerMerge m;
    assert(!m.hasSource());
    m.meta("DAB", "Testfunk Radio", "", "");
    assert(!m.hasSource());
    m.source("DAB", "PLAY", "53249");
    assert(m.hasSource());
}

int main() {
    testRecordRoundTrip();
    testRecordSanitizes();
    testRecordCutsArtistThenTitle();
    testParse();
    testSidFromObjId();
    testMergeStartMetaFirst();
    testMergeStartSourceFirst();
    testMergeSameSourceKeepsMeta();
    testMergeStationChange();
    testMergeToBluetooth();
    testMergeMetaOtherSource();
    testFmCarriesNoTexts();
    testHasSource();
    printf("test_cds_tuner OK\n");
    return 0;
}
