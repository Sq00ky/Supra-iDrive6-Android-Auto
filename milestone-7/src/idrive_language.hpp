// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_IDRIVE_LANGUAGE_HPP
#define NBT_IDRIVE_LANGUAGE_HPP

#include <stdlib.h>
#include "display_language.hpp"
#include "nbt_paths.hpp"

namespace nbt {

static const char* const kIdriveLanguageFile = "idrive-language";

inline DisplayLanguage readIdriveLanguage(DisplayLanguage fallback = kDisplayEn) {
    char code[12];
    flagText(kIdriveLanguageFile, code, sizeof(code));
    const int language = atoi(code);
    return language > 0 ? displayLanguageForCds(language) : fallback;
}

} // namespace nbt
#endif
