// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_DISPLAY_LANGUAGE_HPP
#define NBT_DISPLAY_LANGUAGE_HPP

namespace nbt {

enum DisplayLanguage {
    kDisplayEn, kDisplayDe, kDisplayEs, kDisplayFr, kDisplayIt,
    kDisplayPt, kDisplayRu, kDisplayPl, kDisplayHu, kDisplayTr, kDisplayLanguageCount
};

// BMW CDS vehicle.language. The RHMI text archive shares text for the regional English, Spanish and French variants.
inline DisplayLanguage displayLanguageForCds(int code) {
    switch (code) {
        case 1: return kDisplayDe;
        case 4: case 16: return kDisplayEs;
        case 6: case 15: return kDisplayFr;
        case 5: return kDisplayIt;
        case 17: case 24: return kDisplayPt;
        case 14: return kDisplayRu;
        case 18: return kDisplayPl;
        case 21: return kDisplayHu;
        case 20: return kDisplayTr;
        default: return kDisplayEn;
    }
}

struct TrackActionLabels { const char* previous; const char* next; };

inline const TrackActionLabels& trackActionLabels(DisplayLanguage language) {
    static const TrackActionLabels labels[kDisplayLanguageCount] = {
        { "Previous", "Next" },
        { "Vorheriger", "Nächster" },
        { "Anterior", "Siguiente" },
        { "Précédent", "Suivant" },
        { "Precedente", "Successivo" },
        { "Anterior", "Seguinte" },
        { "Предыдущий", "Следующий" },
        { "Poprzedni", "Następny" },
        { "Előző", "Következő" },
        { "Önceki", "Sonraki" },
    };
    return labels[language];
}

} // namespace nbt
#endif
