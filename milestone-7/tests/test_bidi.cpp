// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Right-to-left text for the J29 cluster (cluster/bidi.hpp): logical order in, left-to-right drawing order out.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

#include "cluster/bidi.hpp"
#include "cluster/j29_graph.hpp"
#include "cluster/ric_list.hpp"

using nbt::bidi::reorder;
using nbt::kombinav::Bytes;

// Hebrew and Arabic letters by name, so the order in the source is the order of the bytes whatever the editor does.
#define ALEF "\xD7\x90"
#define BET "\xD7\x91"
#define GIMEL "\xD7\x92"
#define DALET "\xD7\x93"
#define HE "\xD7\x94"
#define QAMATS "\xD6\xB8"      // a combining vowel point
#define SEEN "\xD8\xB3"
#define LAM "\xD9\x84"
#define MEEM "\xD9\x85"
#define AR1 "\xD9\xA1"         // Arabic-Indic digits 1 and 2
#define AR2 "\xD9\xA2"
#define RLM "\xE2\x80\x8F"

static void check(const std::string& in, const std::string& want) {
    const std::string got = reorder(in);
    if (got != want) {
        printf("in  '%s'\nwant '%s'\ngot  '%s'\n", in.c_str(), want.c_str(), got.c_str());
        assert(false);
    }
}

static bool contains(const Bytes& b, const Bytes& what) {
    for (size_t i = 0; i + what.size() <= b.size(); ++i)
        if (std::equal(what.begin(), what.end(), b.begin() + i)) return true;
    return false;
}

int main() {
    // nothing right to left: byte for byte, invalid UTF-8 and direction marks included
    check("", "");
    check("Main St (A1) 12:30", "Main St (A1) 12:30");
    check("\xC3\x84" "b \xF0\x9F\x9A\x97 \xFF", "\xC3\x84" "b \xF0\x9F\x9A\x97 \xFF");
    check("a\xE2\x80\x8E" "b", "a\xE2\x80\x8E" "b");

    // one word, several words
    check(ALEF BET GIMEL, GIMEL BET ALEF);
    check(ALEF BET " " GIMEL DALET, DALET GIMEL " " BET ALEF);
    check(SEEN LAM MEEM, MEEM LAM SEEN);

    // numbers and Latin words keep their own order
    check(ALEF BET " 42", "42 " BET ALEF);
    check(ALEF " 12.5 " BET, BET " 12.5 " ALEF);
    check(ALEF " ABC def " BET, BET " ABC def " ALEF);
    check(SEEN " " AR1 AR2, AR1 AR2 " " SEEN);
    check("Waze " ALEF BET, "Waze " BET ALEF);                  // starts in Latin: a left-to-right line
    check("Spotify - " ALEF BET " " GIMEL, "Spotify - " GIMEL " " BET ALEF);
    check("42 " ALEF BET, BET ALEF " 42");                      // digits don't decide the direction

    // punctuation: the end of a right-to-left line is on its left; brackets are mirrored
    check(ALEF BET "...", "..." BET ALEF);
    check(ALEF " (" BET ")", "(" BET ") " ALEF);
    check(ALEF " (Remix)", "(Remix) " ALEF);
    check(ALEF " [feat. DJ] " BET, BET " [feat. DJ] " ALEF);
    check(ALEF " - " BET, BET " - " ALEF);

    // a vowel point stays after its letter; direction marks are not sent
    check(ALEF QAMATS BET, BET ALEF QAMATS);
    check(RLM ALEF BET, BET ALEF);

    // a line too long for the cluster: cut at its logical end with "...", which then shows on its left
    using nbt::bidi::fitLine;
    check(fitLine(ALEF BET GIMEL DALET HE ALEF BET, 6), "..." GIMEL BET ALEF);
    check(fitLine(ALEF BET " " GIMEL DALET HE ALEF, 6), "..." BET ALEF);    // no space before the dots
    check(fitLine(ALEF QAMATS BET GIMEL DALET HE ALEF BET, 6), "..." GIMEL BET ALEF QAMATS);  // marks take no room
    assert(fitLine(ALEF QAMATS BET GIMEL DALET HE, 5) == ALEF QAMATS BET GIMEL DALET HE);
    assert(fitLine(ALEF BET GIMEL DALET HE, 5) == ALEF BET GIMEL DALET HE);   // fits
    assert(fitLine(ALEF BET GIMEL DALET HE, 0) == ALEF BET GIMEL DALET HE);   // 0 = no cut
    assert(fitLine("abcdefgh", 4) == "abcdefgh");                             // left to right: the cluster's cut is fine
    assert(fitLine(ALEF BET GIMEL DALET HE, 3) == ALEF BET GIMEL);            // too short for dots
    check(fitLine("Waze - " ALEF BET GIMEL DALET HE, 11), "Waze - " ALEF "...");   // a left-to-right line: dots on the right
    check(fitLine(RLM ALEF BET GIMEL DALET HE ALEF BET, 6), "..." GIMEL BET ALEF);
    assert(nbt::bidi::drawnChars(ALEF QAMATS BET RLM) == 2);
    assert(nbt::bidi::hasRightToLeft("a " AR1) && !nbt::bidi::hasRightToLeft("abc 123"));

    // NBT_KOMBI_BIDI=0 turns it off
    setenv("NBT_KOMBI_BIDI", "0", 1);
    assert(nbt::bidi::visualOrder(ALEF BET) == ALEF BET);
    unsetenv("NBT_KOMBI_BIDI");
    assert(nbt::bidi::visualOrder(ALEF BET) == BET ALEF);

    // what goes on the wire: the cluster list text model ...
    Bytes frame;
    assert(nbt::riclist::textFrame(0x64, 5, ALEF BET GIMEL, frame));
    assert(contains(frame, nbt::kombinav::utf16be(GIMEL BET ALEF)));
    assert(!contains(frame, nbt::kombinav::utf16be(ALEF BET GIMEL)));

    // ... and the road name of the guidance graph
    nbt::kombinav::Graph g;
    std::vector<nbt::kombinav::Frame> frames;
    assert(g.start(0, ALEF BET GIMEL, "600", -1, frames));
    unsigned visual = 0, logical = 0;
    for (size_t i = 0; i < frames.size(); ++i) {
        visual += contains(frames[i].body, nbt::kombinav::utf16be(GIMEL BET ALEF));
        logical += contains(frames[i].body, nbt::kombinav::utf16be(ALEF BET GIMEL));
    }
    assert(visual > 0 && logical == 0);

    printf("bidi: all tests passed\n");
    return 0;
}
