// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_FAVOURITE_COMPOSITION_HPP
#define NBT_FAVOURITE_COMPOSITION_HPP
#include "lm_client.hpp"
namespace nbt {
// Keep the native capture source behind AA in the same committed composition.
// No source/destination rectangle, viewport or AA visibility changes here.
inline bool applyFavouriteComposition(LmClient& lm, unsigned aa, int pill, bool preview) {
    if (!lm.begin("favourites preview")) return false;
    unsigned surfaces[4]; unsigned n = 0;
    if (pill > 0) surfaces[n++] = (unsigned)pill;
    if (preview) surfaces[n++] = 1283;
    surfaces[n++] = aa;
    if (preview) surfaces[n++] = 256;
    lm.visibility(256, preview);
    lm.renderOrder(0x80000000u, surfaces, n);
    return lm.commit();
}
}
#endif
