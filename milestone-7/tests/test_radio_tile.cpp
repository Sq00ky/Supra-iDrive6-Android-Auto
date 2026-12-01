// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// radio_tile: what the media tile shows and when it is sent.
#include "radio/radio_tile.hpp"
#include "radio_fixtures.hpp"

#include <assert.h>
#include <string.h>

static const uint32_t kLater = 10000;

static void dabAudible(RadioState& s) {
    tableMsg(s, bytes(kTableDab));
}

static void fmAudible(RadioState& s) {
    tableMsg(s, bytes(kTableFm));
}

static void fmHeard(RadioState& s, int pi, uint32_t freqKHz = 100000) {
    fmAudible(s);
    fmMsg(s, kMostFktFmStation, fmStation("TESTFUNK", freqKHz, pi), 1);
}

static void dabStationShown(RadioState& s, uint32_t nowMs = 0) {
    dabAudible(s);
    dabMsg(s, kMostFktDabStation, dabStation(0xD001, "TESTFUNK", "Testfunk Radio"), nowMs);
}

static void testNothingBeforeContent() {
    RadioState s;
    assert(!radioTileView(s, false, 0).show);
}

static void testSelectedTunerShowsBeforeItSpeaks() {
    RadioState s;
    dabAudible(s);
    RadioTileView v = radioTileView(s, false, 0);
    assert(v.show && v.source == "DAB" && v.song == "DAB");

    RadioState t;
    dabStationShown(t);
    assert(radioTileView(t, false, 10).song == "Testfunk Radio");
    fmAudible(t);
    assert(!t.fm.spoke);
    v = radioTileView(t, false, 20);
    assert(v.show && v.source == "FM" && v.song == "FM" && v.album.empty());
}

static void testTitleBold() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktDlPlus, dlPlus("Probe Titel", "Probe Artist"));
    const RadioTileView v = radioTileView(s, false, kLater);
    assert(v.show && !v.hold);
    assert(v.song == "Probe Titel");
    assert(v.artist == "Probe Artist");
    assert(v.album == "Testfunk Radio");
    assert(v.source == "DAB");
    assert(v.state == 2);
}

static void testWithoutTitle() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktDlPlus, dlPlus("Probe Titel", ""));
    RadioTileView v = radioTileView(s, false, kLater);
    assert(v.song == "Probe Titel" && v.artist == "Testfunk Radio");
    dabMsg(s, kMostFktDlPlus, dlPlus("", "Probe Artist"));
    v = radioTileView(s, false, kLater);
    assert(v.song == "Testfunk Radio" && v.artist == "");
    dabMsg(s, kMostFktDynamicLabel, label("Lauftext Probe"));
    v = radioTileView(s, false, kLater);
    assert(v.song == "Testfunk Radio" && v.artist == "Lauftext Probe");
    dabMsg(s, kMostFktDynamicLabel, label(""));
    assert(radioTileView(s, false, kLater).artist == "");
}

static void testAlbumOnlyWithSecondLine() {
    RadioState s;
    dabStationShown(s);
    RadioTileView v = radioTileView(s, false, kLater);
    assert(v.song == "Testfunk Radio" && v.artist.empty() && v.album.empty() && v.stationKnown);
    dabMsg(s, kMostFktDynamicLabel, label("Lauftext Probe"));
    v = radioTileView(s, false, kLater);
    assert(v.artist == "Lauftext Probe" && v.album == "Testfunk Radio");
    dabMsg(s, kMostFktDlPlus, dlPlus("Probe Titel", ""));
    v = radioTileView(s, false, kLater);
    assert(v.song == "Probe Titel" && v.artist == "Testfunk Radio" && v.album == "Testfunk Radio");
}

static void testFmTitleBold() {
    RadioState s;
    fmHeard(s, 0xD002);
    fmMsg(s, kMostFktDlPlus, dlPlus("Probe Titel", "Probe Artist"));
    const RadioTileView v = radioTileView(s, false, kLater);
    assert(v.song == "Probe Titel" && v.artist == "Probe Artist" && v.source == "FM");
}

static void testTitleWithFallbackName() {
    RadioState s;
    dabAudible(s);
    dabMsg(s, kMostFktDlPlus, dlPlus("Probe Titel", ""));
    const RadioTileView v = radioTileView(s, false, kLater);
    assert(v.song == "Probe Titel" && v.artist == "DAB");
}

static void testHoldWhileTuning() {
    RadioState s;
    dabAudible(s);
    dabMsg(s, kMostFktDabStation, bytes(kDabTuning), 1000);
    RadioTileView v = radioTileView(s, false, 2000);
    assert(!v.show && v.hold && v.holdUntilMs == 4000);
    v = radioTileView(s, false, 3999);
    assert(!v.show && v.hold);
    v = radioTileView(s, false, 4001);
    assert(v.show && !v.hold && v.song == "DAB");

    dabMsg(s, kMostFktDabStation, dabStation(0xD001, "TESTFUNK", "Testfunk Radio"), 1770);
    v = radioTileView(s, false, 1800);
    assert(v.show && !v.hold && v.song == "Testfunk Radio");
}

static void testHoldAcrossClockWrap() {
    RadioState s;
    dabAudible(s);
    const uint32_t start = 0xFFFFFF00u;
    dabMsg(s, kMostFktDabStation, bytes(kDabTuning), start);
    RadioTileView v = radioTileView(s, false, start + 2000);
    assert(!v.show && v.hold && v.holdUntilMs == start + 3000);
    assert(radioTileView(s, false, start + 3001).show);
}

static void testFmTuningHolds() {
    RadioState s;
    fmAudible(s);
    fmMsg(s, kMostFktFmStation, fmStation("TESTFUNK", 100000, 0xD002), 500);
    fmMsg(s, kMostFktFmStation, fmStation("", 101000, 0xD001), 1000);
    assert(s.fm.tuning);
    RadioTileView v = radioTileView(s, false, 2000);
    assert(!v.show && v.hold && v.holdUntilMs == 4000);
}

// Only the shown tuner holds: the FM tuner tuning in the background leaves the DAB tile alone.
static void testHoldOnlyForShownTuner() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktDynamicLabel, label("Lauftext Probe"));
    fmMsg(s, kMostFktFmStation, fmStation("TESTFUNK", 100000, 0xD001), 500);
    fmMsg(s, kMostFktFmStation, fmStation("", 101000, 0xD002), 1000);
    assert(s.fm.tuning && s.tuner == kTunerDab && s.audible == 1);
    const RadioTileView v = radioTileView(s, false, 3500);   // the DL+ wait is over, the FM tune hold is not
    assert(v.show && !v.hold && v.source == "DAB" && v.song == "Testfunk Radio" && v.artist == "Lauftext Probe");
}

// The radio stops while the tuner tunes: the tile gives up at once, with the fallback name.
static void testStoppedDoesNotHold() {
    RadioState s;
    dabAudible(s);
    dabMsg(s, kMostFktDabStation, bytes(kDabTuning), 1000);
    assert(radioTileView(s, false, 1200).hold);
    tableMsg(s, bytes(kTableDabDisplaced));
    RadioTileView v = radioTileView(s, false, 1500);
    assert(v.show && !v.hold && v.state == 1 && v.source == "DAB" && v.song == "DAB");

    RadioState u;
    dabMsg(u, kMostFktDabStation, bytes(kDabTuning), 1000);
    assert(u.audible == -1 && radioTileView(u, false, 1500).hold);
    v = radioTileView(u, true, 1500);
    assert(v.show && !v.hold && v.state == 1 && v.song == "DAB");
}

static void testWaitForDlPlus() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktDynamicLabel, label("Testtitel - Testinterpret"), 1000);
    RadioTileView v = radioTileView(s, false, 1500);
    assert(!v.show && v.hold && v.holdUntilMs == 4000);
    assert(v.holdReason && strcmp(v.holdReason, "waiting for DL+") == 0);
    dabMsg(s, kMostFktDlPlus, dlPlus("Testtitel", "Testinterpret"), 1700);
    v = radioTileView(s, false, 1700);
    assert(v.show && !v.hold && v.song == "Testtitel");
}

static void testWaitTimesOut() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktDynamicLabel, label("Testlauftext"), 1000);
    assert(radioTileView(s, false, 3999).hold);
    const RadioTileView v = radioTileView(s, false, 4000);
    assert(v.show && !v.hold && v.song == "Testfunk Radio" && v.artist == "Testlauftext");
}

static void testWaitDoesNotExtend() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktDynamicLabel, label("Testlauftext eins"), 1000);
    dabMsg(s, kMostFktDynamicLabel, label("Testlauftext zwei"), 2000);
    dabMsg(s, kMostFktDynamicLabel, label("Testlauftext drei"), 3000);
    const RadioTileView v = radioTileView(s, false, 4000);
    assert(v.show && !v.hold && v.song == "Testfunk Radio" && v.artist == "Testlauftext drei");
}

static void testLateDlPlusSwitchesOnce() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktDynamicLabel, label("Testtitel - Testinterpret"), 1000);
    RadioTileView v = radioTileView(s, false, 4000);
    assert(v.show && v.song == "Testfunk Radio" && v.artist == "Testtitel - Testinterpret");
    dabMsg(s, kMostFktDlPlus, dlPlus("Testtitel", "Testinterpret"), 4100);
    v = radioTileView(s, false, 4100);
    assert(v.show && !v.hold && v.song == "Testtitel" && v.artist == "Testinterpret");
}

static void testStoppedDoesNotWait() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktDynamicLabel, label("Testlauftext"), 1000);
    tableMsg(s, bytes(kTableNoAudio));
    const RadioTileView v = radioTileView(s, false, 1100);
    assert(v.show && !v.hold && v.state == 1);
}

static void testWaitOnlyForShownTuner() {
    RadioState s;
    dabStationShown(s);
    fmMsg(s, kMostFktRadioText, radioText("Testlauftext"), 1000);
    assert(s.fm.plusWaiting && s.tuner == kTunerDab);
    const RadioTileView v = radioTileView(s, false, 1100);
    assert(v.show && !v.hold && v.source == "DAB");
}

static void testLateDlPlusInsideWait() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktDynamicLabel, label("Testtitel - Testinterpret"), 1000);
    assert(radioTileView(s, false, 3899).hold);
    dabMsg(s, kMostFktDlPlus, dlPlus("Testtitel", "Testinterpret"), 3900);
    const RadioTileView v = radioTileView(s, false, 3900);
    assert(v.show && !v.hold && v.song == "Testtitel");
}

static void testWaitAcrossClockWrap() {
    RadioState s;
    dabStationShown(s);
    const uint32_t start = 0xFFFFFF00u;
    dabMsg(s, kMostFktDynamicLabel, label("Testlauftext"), start);
    RadioTileView v = radioTileView(s, false, start + 2000);
    assert(!v.show && v.hold && v.holdUntilMs == start + 3000);
    assert(radioTileView(s, false, start + 3001).show);
}

static void testFirstTextAfterStationNoWait() {
    RadioState s;
    dabAudible(s);
    dabMsg(s, kMostFktDabStation, bytes(kDabTuning), 0);
    dabMsg(s, kMostFktDabStation, dabStation(0xD001, "TESTFUNK", "Testfunk Radio"), 500);
    dabMsg(s, kMostFktDynamicLabel, label("Testlauftext eins"), 800);
    RadioTileView v = radioTileView(s, false, 1100);
    assert(v.show && !v.hold && v.song == "Testfunk Radio" && v.artist == "Testlauftext eins");
    dabMsg(s, kMostFktDynamicLabel, label("Testlauftext zwei"), 1200);
    v = radioTileView(s, false, 1300);
    assert(!v.show && v.hold && v.holdUntilMs == 4200);
}

static void testSourceSwitchClearsWaits() {
    RadioState s;
    dabStationShown(s);
    fmMsg(s, kMostFktRadioText, radioText("Testlauftext"), 1000);
    fmAudible(s);
    const RadioTileView v = radioTileView(s, false, 1600);
    assert(v.show && !v.hold && v.source == "FM");
}

static void testFallbackNames() {
    RadioState d;
    dabAudible(d);
    dabMsg(d, kMostFktDynamicLabel, label("Lauftext Probe"));
    RadioTileView v = radioTileView(d, false, kLater);
    assert(v.show && v.song == "DAB" && v.album.empty() && !v.stationKnown && v.source == "DAB");

    RadioState f;
    fmAudible(f);
    fmMsg(f, kMostFktFmStation, fmStation("", 100000, -1), 1);
    v = radioTileView(f, false, 10);
    assert(v.show && v.song == "FM 100.0" && v.album.empty() && !v.stationKnown && v.source == "FM");
    fmMsg(f, kMostFktFmStation, fmStation("", 101000, -1), 1);
    assert(radioTileView(f, false, 5000).song == "FM 101.0");
    fmMsg(f, kMostFktFmStation, fmStation("", 100060, -1), 1);
    assert(radioTileView(f, false, 5000).song == "FM 100.1");
    fmMsg(f, kMostFktFmStation, fmStation("", 1017, -1), 1);
    assert(radioTileView(f, false, 5000).song == "AM 1017");

    RadioState n;
    fmAudible(n);
    fmMsg(n, kMostFktRadioText, radioText("Lauftext Probe"));
    v = radioTileView(n, false, kLater);
    assert(v.show && v.song == "FM" && v.artist == "Lauftext Probe");
}

static void testFmWithName() {
    RadioState s;
    fmHeard(s, 0xD002);
    const RadioTileView v = radioTileView(s, false, 10);
    assert(v.show && v.song == "TESTFUNK" && v.album.empty() && v.stationKnown && v.source == "FM");
}

static void testPlaceholderJpeg() {
    const std::vector<uint8_t> p = radioPlaceholderArt();
    assert(p.size() >= 4 && p.size() <= 10240);
    assert(p[0] == 0xFF && p[1] == 0xD8 && p[p.size() - 2] == 0xFF && p[p.size() - 1] == 0xD9);
    size_t sof = 0;
    for (size_t i = 2; i + 9 < p.size() && sof == 0; ++i)
        if (p[i] == 0xFF && p[i + 1] == 0xC0) sof = i;
    assert(sof != 0);
    assert(((p[sof + 5] << 8) | p[sof + 6]) == 457 && ((p[sof + 7] << 8) | p[sof + 8]) == 408);
}

static void testArt() {
    RadioState s;
    dabStationShown(s);
    assert(radioTileView(s, false, 10).art == radioPlaceholderArt());
    dabMsg(s, kMostFktLogo, bytes(kLogo));
    assert(radioTileView(s, false, 10).art == s.dab.logo);
    dabMsg(s, kMostFktSlideAnnounce, announce(5));
    dabMsg(s, kMostFktSlide, slide(5, 0x05));
    const RadioTileView v = radioTileView(s, false, 10);
    assert(v.art == s.dab.slide && v.art != s.dab.logo);
    assert(radioTileArt(s, kTunerDab) == s.dab.slide);
}

static void testFmArtSameProgramme() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktLogo, bytes(kLogo));
    fmHeard(s, 0xD001);
    RadioTileView v = radioTileView(s, false, kLater);
    assert(v.source == "FM" && !s.dab.logo.empty() && v.art == s.dab.logo);
    dabMsg(s, kMostFktSlideAnnounce, announce(5));
    dabMsg(s, kMostFktSlide, slide(5, 0x05));
    v = radioTileView(s, false, kLater);
    assert(v.art == s.dab.slide && v.art != s.dab.logo);
}

static void testFmArtOtherProgramme() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktLogo, bytes(kLogo));
    fmHeard(s, 0xD002);
    const RadioTileView v = radioTileView(s, false, kLater);
    assert(v.source == "FM" && v.art == radioPlaceholderArt());
}

static void testFmFrequencyIsNotProgramme() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktLogo, bytes(kLogo));
    fmHeard(s, -1, 0xD001);
    assert(s.fm.idIsFreq && s.fm.id == s.dab.id);
    const RadioTileView v = radioTileView(s, false, kLater);
    assert(v.source == "FM" && v.art == radioPlaceholderArt());
}

static void testStationChangeShowsPlaceholder() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktLogo, bytes(kLogo));
    dabMsg(s, kMostFktDabStation, bytes(kDabTuning), 1000);
    RadioTileView v = radioTileView(s, false, 2000);
    assert(!v.show && v.hold);
    v = radioTileView(s, false, 4001);
    assert(v.show && v.song == "DAB" && v.art == radioPlaceholderArt() && v.art != s.dab.logo);
}

static void testState() {
    RadioState s;
    dabStationShown(s);
    assert(s.audible == 1 && radioTileView(s, false, 10).state == 2);
    assert(radioTileView(s, true, 10).state == 2);
    tableMsg(s, bytes(kTableNoAudio));
    assert(s.audible == 0 && radioTileView(s, true, 10).state == 1);
    assert(radioTileView(s, false, 10).state == 1);

    RadioState u;
    dabMsg(u, kMostFktDynamicLabel, label("Lauftext Probe"));
    assert(u.audible == -1);
    assert(radioTileView(u, true, kLater).state == 1);
    assert(radioTileView(u, false, kLater).state == 2);
}

static void testUnknownTunerPrefersDab() {
    RadioState s;
    fmMsg(s, kMostFktFmStation, fmStation("TESTFUNK", 100000, 0xD002));
    assert(s.tuner == kTunerNone);
    RadioTileView v = radioTileView(s, false, 10);
    assert(v.show && v.source == "FM");
    dabMsg(s, kMostFktDynamicLabel, label("Lauftext Probe"));
    v = radioTileView(s, false, kLater);
    assert(v.show && v.source == "DAB");
}

static void checkNeverEmpty(const RadioState& s, uint32_t nowMs) {
    const RadioTileView v = radioTileView(s, false, nowMs);
    assert(!v.show || !v.song.empty());
    assert(!v.show || !v.art.empty());
}

static void testNeverEmptySong() {
    RadioState s;
    dabStationShown(s, 0);
    dabMsg(s, kMostFktLogo, bytes(kLogo));
    checkNeverEmpty(s, 100);
    const uint8_t empty2[] = {0x00, 0x00};
    const uint8_t empty3[] = {0x00, 0x00, 0x00};
    dabMsg(s, kMostFktDabStation, bytes(kDabTuning), 1000);
    checkNeverEmpty(s, 1000);
    dabMsg(s, kMostFktLogo, bytes(kNoLogo), 1000);
    checkNeverEmpty(s, 1000);
    dabMsg(s, kMostFktDynamicLabel, label(""), 1000);
    checkNeverEmpty(s, 1000);
    dabMsg(s, kMostFktDlPlus, bytes(empty2), 1000);
    checkNeverEmpty(s, 1000);
    dabMsg(s, kMostFktSlideAnnounce, bytes(empty3), 1000);
    checkNeverEmpty(s, 1000);
    for (uint32_t t = 1000; t <= 5000; t += 250) checkNeverEmpty(s, t);
    dabMsg(s, kMostFktDabStation, dabStation(0xD001, "TESTFUNK", "Testfunk Radio"), 1770);
    checkNeverEmpty(s, 1770);
    dabMsg(s, kMostFktLogo, bytes(kLogo), 1780);
    checkNeverEmpty(s, 1780);
    dabMsg(s, kMostFktDynamicLabel, label("Lauftext Probe"), 1790);
    checkNeverEmpty(s, 1790);
    dabMsg(s, kMostFktDlPlus, dlPlus("Probe Titel", "Probe Artist"), 1800);
    checkNeverEmpty(s, 1800);
    assert(radioTileView(s, false, 1800).show);
}

static void testPacer() {
    RadioTilePacer p;
    assert(!p.due(0) && p.msUntilDue(0) == 0xFFFFFFFFu);
    p.changed(0);
    assert(!p.due(299) && p.due(300));
    assert(p.msUntilDue(100) == 200);
    assert(p.msUntilDue(300) == 0);

    p.sent();
    assert(!p.due(10000) && p.msUntilDue(10000) == 0xFFFFFFFFu);
    for (uint32_t t = 0; t <= 800; t += 200) p.changed(t);
    assert(!p.due(900));
    assert(p.due(1000));
    assert(p.msUntilDue(900) == 100);

    p.sent();
    p.holdUntil(4000);
    assert(!p.due(3999));
    assert(p.msUntilDue(3500) == 500);
    assert(p.due(4000) && p.msUntilDue(4000) == 0);
    p.sent();
    assert(p.msUntilDue(3500) == 0xFFFFFFFFu);
}

static void testPacerHoldAfterSent() {
    RadioTilePacer p;
    p.changed(0);
    p.sent();
    p.holdUntil(4000);
    assert(p.msUntilDue(3500) == 500);
    assert(!p.due(3999) && p.due(4000));
}

static void testPacerWrap() {
    RadioTilePacer p;
    const uint32_t t0 = 0xFFFFFF00u;
    p.changed(t0);
    assert(!p.due(t0 + 299) && p.due(t0 + 300));
    assert(p.msUntilDue(t0 + 100) == 200);
    p.sent();
    p.holdUntil(t0 + 1000);
    assert(!p.due(t0 + 999) && p.due(t0 + 1000));
    p.reset();
    assert(p.msUntilDue(0) == 0xFFFFFFFFu);
}

static void testChanged() {
    RadioState s;
    dabStationShown(s);
    dabMsg(s, kMostFktLogo, bytes(kLogo));
    const RadioTileView v = radioTileView(s, false, 10);
    RadioTileSent last;
    assert(!last.valid && radioTileChanged(last, v));
    radioTileRemember(last, v);
    assert(last.valid && !radioTileChanged(last, v));

    RadioTileView w = v;
    w.art[w.art.size() - 1] ^= 0x01;
    assert(w.art.size() == v.art.size() && radioTileChanged(last, w));
    w = v;
    w.song = "Anderer Funk";
    assert(radioTileChanged(last, w));
    w = v;
    w.artist = "Probe";
    assert(radioTileChanged(last, w));
    w = v;
    w.album = "Probe";
    assert(radioTileChanged(last, w));
    w = v;
    w.source = "FM";
    assert(radioTileChanged(last, w));
    w = v;
    w.state = 1;
    assert(radioTileChanged(last, w));
}

static void testTileFromCdsAtStart() {
    RadioState s;
    applyCds(s, cds("DAB", 0xD001, "Testfunk Radio", "Song One", "Artist"));
    const RadioTileView v = radioTileView(s, false, 0);
    assert(v.show && v.state == 2 && v.source == "DAB");
    assert(v.song == "Song One" && v.artist == "Artist" && v.album == "Testfunk Radio");
}

static void testPausedTileKeepsCdsStation() {
    RadioState s;
    applyCds(s, cds("DAB", 0xD001, "Testfunk Radio"));
    tableMsg(s, bytes(kTableNoAudio));
    applyCds(s, cds("DAB", 0xD001, ""));
    applyCds(s, cds("", 0, ""));
    const RadioTileView v = radioTileView(s, true, kLater);
    assert(v.show && v.state == 1 && v.source == "DAB" && v.song == "Testfunk Radio" && v.stationKnown);
}

int main() {
    testNothingBeforeContent();
    testSelectedTunerShowsBeforeItSpeaks();
    testTitleBold();
    testWithoutTitle();
    testAlbumOnlyWithSecondLine();
    testFmTitleBold();
    testTitleWithFallbackName();
    testHoldWhileTuning();
    testHoldAcrossClockWrap();
    testFmTuningHolds();
    testHoldOnlyForShownTuner();
    testStoppedDoesNotHold();
    testWaitForDlPlus();
    testWaitTimesOut();
    testWaitDoesNotExtend();
    testLateDlPlusSwitchesOnce();
    testStoppedDoesNotWait();
    testWaitOnlyForShownTuner();
    testLateDlPlusInsideWait();
    testWaitAcrossClockWrap();
    testFirstTextAfterStationNoWait();
    testSourceSwitchClearsWaits();
    testFallbackNames();
    testFmWithName();
    testPlaceholderJpeg();
    testArt();
    testFmArtSameProgramme();
    testFmArtOtherProgramme();
    testFmFrequencyIsNotProgramme();
    testStationChangeShowsPlaceholder();
    testState();
    testUnknownTunerPrefersDab();
    testNeverEmptySong();
    testPacer();
    testPacerHoldAfterSent();
    testPacerWrap();
    testChanged();
    testTileFromCdsAtStart();
    testPausedTileKeepsCdsStation();
    printf("test_radio_tile ok\n");
    return 0;
}
