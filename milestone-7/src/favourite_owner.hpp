// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_FAVOURITE_OWNER_HPP
#define NBT_FAVOURITE_OWNER_HPP
namespace nbt {
// Whether the favourite overlay loop belongs to the state record it just read. The overlay thread starts before the
// main loop writes its first /dev/shmem/nbt-aad-state record, so at first the file is missing or still names the
// previous nbt-aad (Force Stop, restart). Treating that as "owner gone" ended the loop at once: issue #373, G30 and F30
// logs print "overlay live" and then "overlay stopped" within a second, every run, and the bar never shows over AA.
// Only a dead owner ends the loop; a record for another pid means "not ours yet".
enum FavouriteOwnerVerdict { kFavouriteOwnerOurs = 0, kFavouriteOwnerNotYet, kFavouriteOwnerGone };
inline FavouriteOwnerVerdict favouriteOwnerVerdict(int owner, int statePid, bool ownerAlive) {
    if (!owner) return kFavouriteOwnerOurs;            // standalone run without an owner: any record will do
    if (!ownerAlive) return kFavouriteOwnerGone;
    return statePid == owner ? kFavouriteOwnerOurs : kFavouriteOwnerNotYet;
}
}
#endif
