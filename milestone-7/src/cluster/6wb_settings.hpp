// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "../nbt_paths.hpp"

namespace nbt {

// The menu only writes this marker when scrolling is off.
// Меню создаёт этот файл только при выключенной прокрутке.
static const char* const k6wbStreetScrollOffFlag = "6wb-street-scroll-off";
inline bool streetScroll6wbEnabled() { return !flagSet(k6wbStreetScrollOffFlag); }

}
