// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for the Display density (DPI) setting (src/nbt_env.hpp): what the Settings page saves, how a step moves it,
// and which DPI nbt-aad uses (NBT_VID_DPI > the page's vid-dpi file > nbt-aad's default).
#include "../src/nbt_env.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main() {
    // the page's file
    assert(nbt::vidDpiParse("160") == 160);
    assert(nbt::vidDpiParse("160\n") == 160 && nbt::vidDpiParse(" 150 \r\n") == 150);
    assert(nbt::vidDpiParse("") == 0 && nbt::vidDpiParse(NULL) == 0 && nbt::vidDpiParse("abc") == 0);
    assert(nbt::vidDpiParse("16x") == 0 && nbt::vidDpiParse("-140") == 0 && nbt::vidDpiParse("99999999999") == 0);
    assert(nbt::vidDpiParse("79") == 0 && nbt::vidDpiParse("80") == 80 && nbt::vidDpiParse("320") == 320 &&
           nbt::vidDpiParse("321") == 0);
    printf("parse OK\n");

    // nbt-aad's default: unchanged from sdr_builder.cpp before the page (140 / MINI 152 at 720p, scaled)
    assert(nbt::vidDpiDefault(1280, false) == 140 && nbt::vidDpiDefault(1280, true) == 152);
    assert(nbt::vidDpiDefault(800, false) == 88 && nbt::vidDpiDefault(1920, false) == 210);
    printf("default OK\n");

    // steps start from the default when nothing is saved, and stay in range
    assert(nbt::vidDpiStep(0, 140, 10) == 150 && nbt::vidDpiStep(0, 140, -1) == 139);
    assert(nbt::vidDpiStep(150, 140, 10) == 160 && nbt::vidDpiStep(150, 140, -10) == 140);
    assert(nbt::vidDpiStep(85, 140, -10) == nbt::kVidDpiMin && nbt::vidDpiStep(315, 140, 10) == nbt::kVidDpiMax);
    assert(nbt::vidDpiParse("80") == nbt::vidDpiStep(80, 140, -1));   // what a step saves always parses back
    printf("step OK\n");

    // precedence
    const char* from = 0;
    assert(nbt::vidDpiChoose(NULL, NULL, 140, &from) == 140 && !strcmp(from, "default"));
    assert(nbt::vidDpiChoose(NULL, "170\n", 140, &from) == 170 && !strcmp(from, "settings"));
    assert(nbt::vidDpiChoose("", "170", 140, &from) == 170 && !strcmp(from, "settings"));   // empty env = not set
    assert(nbt::vidDpiChoose(NULL, "garbage", 140, &from) == 140 && !strcmp(from, "default"));
    assert(nbt::vidDpiChoose("152", "170", 140, &from) == 152 && !strcmp(from, "env"));
    assert(nbt::vidDpiChoose("0", "170", 140, &from) == 0 && !strcmp(from, "env"));      // phone's own DPI
    printf("precedence OK\n");
    printf("[PASS] test_vid_dpi\n");
    return 0;
}
