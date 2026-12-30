// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "../../nbt_paths.hpp"
#include <string>

namespace nbt {

// The menu only writes this marker when scrolling is off.
// Меню создаёт этот файл только при выключенной прокрутке.
static const char* const k6wbStreetScrollOffFlag = "6wb-street-scroll-off";
inline bool streetScroll6wbEnabled() { return !flagSet(k6wbStreetScrollOffFlag); }

enum Hud6wbMode { k6wbHudAuto, k6wbHudF30, k6wbHudF11, k6wbHudOff };
static const char* const k6wbHudFlag = "6wb-hud";
static const char* const k6wbHudValues[] = {"auto", "f30", "f11", "off"};

inline Hud6wbMode hud6wbPreference() {
    char value[24];
    if (flagText(k6wbHudFlag, value, sizeof(value)))
        for (int i = 0; i <= k6wbHudOff; ++i)
            if (!strcmp(value, k6wbHudValues[i])) return (Hud6wbMode)i;
    return k6wbHudAuto;
}

// Model is the coded chassis prefix. / Используем префикс кузова из кодировки.
inline Hud6wbMode hud6wbMode(Hud6wbMode choice, const std::string& model) {
    if (choice != k6wbHudAuto) return choice;
    const std::string chassis = model.substr(0, model.find('-'));
    if (chassis == "F30" || chassis == "F31") return k6wbHudF30;
    if (chassis == "F10" || chassis == "F11") return k6wbHudF11;
    return k6wbHudOff;
}

}
