// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "favourite_owner.hpp"
#include <assert.h>
using namespace nbt;
int main() {
    // #373: before the first record (file missing = pid 0) or with the previous daemon's record, keep waiting.
    assert(favouriteOwnerVerdict(4242, 0, true) == kFavouriteOwnerNotYet);
    assert(favouriteOwnerVerdict(4242, 1111, true) == kFavouriteOwnerNotYet);
    assert(favouriteOwnerVerdict(4242, 4242, true) == kFavouriteOwnerOurs);
    // Only a dead owner ends the loop.
    assert(favouriteOwnerVerdict(4242, 4242, false) == kFavouriteOwnerGone);
    assert(favouriteOwnerVerdict(4242, 1111, false) == kFavouriteOwnerGone);
    // No owner (standalone helper): never ends on the record.
    assert(favouriteOwnerVerdict(0, 1111, true) == kFavouriteOwnerOurs);
    return 0;
}
