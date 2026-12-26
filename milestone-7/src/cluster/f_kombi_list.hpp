// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// FKombiList: the Android Auto track in the F-series (6WA / 6WB) cluster's thumb-wheel pop-up, over MOST. EXPERIMENTAL,
// issue #434. NBT_F_KOMBI_LIST: unset = automatic (on when the MOST registry shows a KOMBI on the ring and iDrive's
// CA/00, car/most_cluster.hpp), 1 = on whatever the registry says, 0 = off.
//
// What iDrive does (car captures 2026-12-07, F30 LCI / 6WA / NBTevo_Y24073J, tcpdump of veom0 TCP 5555):
//   - The pop-up is MOST FBlock CA, instance 00, sent by iDrive's entertainment app (its address changes per boot:
//     0x2023, 0x201B) to the KOMBI 0x0101 as Status (op 0xC): fkt C02 (rows), then C03 (cursor), then C01 (header),
//     all three with the same list id, a byte that goes up by one with every update.
//   - With Bluetooth audio each thumb-wheel step sends a fresh list of three rows (Previous / the track / Next) with
//     the cursor on Previous (1, a step up) or Next (3, a step down), and ~4 s after the last step a cleared list
//     closes the pop-up.
//   - With Android Auto as the audio source iDrive sends nothing on CA/00, which is why the cluster shows no title.
//
// This module copies the Bluetooth pop-up byte for byte, from nbt-aad's own MOST address. Whether the KOMBI draws a
// list that does not come from the address registered for CA/00 is exactly what this build is meant to find out.
//
// The builders below are pure (host-tested in tests/test_f_kombi_list.cpp against the captured bytes); the worker in
// f_kombi_list.cpp does the timing and the sending. Plain C++98 (GCC 4.4.2 on the car).
#ifndef CLUSTER_F_KOMBI_LIST_HPP
#define CLUSTER_F_KOMBI_LIST_HPP

#include <pthread.h>
#include <stdint.h>
#include <string>
#include <vector>

#include "car/most_cluster.hpp"
#include "cluster/spotify_hud.hpp"

namespace nbt {
namespace most { class Client; }
namespace fkombi {

typedef std::vector<uint8_t> Bytes;

static const uint8_t kFBlock = 0xCA;
static const uint8_t kInst = 0x00;
static const uint16_t kKombi = 0x0101;
static const uint16_t kFktHeader = 0xC01, kFktRows = 0xC02, kFktCursor = 0xC03;
enum { kRowPrevious = 1, kRowTitle = 2, kRowNext = 3, kRows = 3 };

// UTF-8 -> UTF-16BE, at most maxUnits units (0 = no limit), never splitting a surrogate pair.
Bytes utf16be(const std::string& s, unsigned maxUnits);

// C02: 00 00 00, the three rows, the terminator row. title is UTF-8.
//   row: [u16 row id][u8 list id][u8 kind][u8 flag][u16 ?][UTF-16BE text][00 00][u8 action]
//   Previous: kind 03, ? 0100, no text, action 02. Track: kind 02, flag 01, ? 0100, the title, action 00.
//   Next: kind 03, ? 0200, no text, action 01. Terminator: ff ff [id] ff ff ff 00 00 00 ff.
Bytes rowsPayload(uint8_t id, const std::string& title, unsigned maxUnits);
// The same three slots, scrolled past Previous or Next. index is a playable track in the phone's window.
Bytes playlistRows(uint8_t id, const Playlist& list, unsigned index, unsigned maxUnits, unsigned& cursor);
// C02 of a cleared list: the prefix and the terminator only.
Bytes clearedRowsPayload(uint8_t id);
// C03: [id][u16 rows][u16 playing row = 0][u16 cursor row]; cursor 0 = cleared.
Bytes cursorPayload(uint8_t id, unsigned cursorRow);
// C01: [id][list type 03 = tracks, 00 = cleared] 00 x9 [04 04 03 | 00 00 00].
Bytes headerPayload(uint8_t id, bool cleared);

class FKombiList {
public:
    enum WheelAction { kPressNone = 0, kPressPrevious = 1, kPressNext = 2, kPressPlaylist = 3 };
    // kTitleUnits: the KOMBI silently drops a list whose title is too long: 6WA 18 works, 31 does not; 6WB 20 works, 26
    // does not. iDrive itself cuts a Bluetooth title to 25 UTF-16 units with no "..." (6WA capture 2026-12-08: "Hooked
    // (Addicted You Might Say)" went out as "Hooked (Addicted You Migh"), which fits both. NBT_F_KOMBI_LIST_TITLE_UNITS
    // overrides it, 1..kMaxTitleUnits.
    enum { kDefaultShowMs = 4000, kDefaultFirstId = 0x01, kTitleUnits = 25, kMaxTitleUnits = 60 };
    // Android Auto's play state as the phone reports it (audio/media_state.hpp MediaState::state), and how long a pause
    // still counts as "Android Auto is the source" (NBT_F_KOMBI_LIST_PAUSED_MS, 0 = only while playing).
    enum { kStateStopped = 1, kStatePlaying = 2, kStatePaused = 3, kDefaultPausedMs = 30000 };
    // Title settle window. A new title goes up at once, but two kinds of change must hold for this long first: a
    // return to the title shown just before, within the window after it changed (during a skip the phone can send the
    // old title again for a moment), and an empty title (a gap between tracks). So a skip shows the new title as soon
    // as it comes and the old one never flashes back. NBT_F_KOMBI_LIST_TITLE_SETTLE_MS overrides it; 0 = off.
    enum { kDefaultTitleSettleMs = 400 };
    // How long a stop straight after playing still counts as playing. Spotify reports stopped between tracks (a skip
    // or a track end) before the next one plays; without this the pop-up closes on a skip and stays closed.
    // NBT_F_KOMBI_LIST_STOPPED_MS overrides it; 0 = a stop closes the pop-up at once.
    enum { kDefaultStoppedMs = 1500 };

    FKombiList();
    ~FKombiList();

    enum Mode { kModeOff = 0, kModeAuto, kModeOn };
    static Mode modeFromEnv();               // NBT_F_KOMBI_LIST: unset / not an on-off word = auto, 1 = on, 0 = off
    static const char* modeName(Mode m);

    // Before client.start(): asks for CA/00 sends with Status and follows the registry. False (logged) when the client
    // refuses. kModeAuto sends only while the registry shows a MOST cluster with the media list
    // (car::MostCluster::hasMediaList); kModeOn always, to the registry's KOMBI or else 0x0101.
    bool attach(most::Client& client, Mode mode);
    // The registry as the MOST client delivers it (also called by attach()'s listener). Never blocks.
    void onRegistry(const std::vector<most::RegistryEntry>& reg);
    // Starts the worker. Reads NBT_F_KOMBI_LIST_SHOW_MS (default 4000), NBT_F_KOMBI_LIST_ID (first list id, hex,
    // default 01) and NBT_F_KOMBI_LIST_ID_STEP (how much the id goes up per update, default 1; 0 = every update uses
    // the same id, to find out whether the KOMBI cares) and NBT_F_KOMBI_LIST_TITLE_UNITS (the title's length limit in
    // UTF-16 units, default kTitleUnits). False when not attached or the thread cannot start.
    bool start();
    // Sends a cleared list if the pop-up is up, then joins the worker.
    void stop();

    // The phone's track and play state (kStatePlaying / kStatePaused / anything else = not playing; any thread, never
    // blocks). The list answers while Android Auto plays, and for pausedMs_ after a pause: the closest the daemon has
    // to "Android Auto is the audio source" (a pick of another source in the iDrive menu only shows as a pause).
    // Nothing to show (no title, stopped, paused too long) closes the pop-up and stops answering the wheel. A title
    // change while the pop-up is up re-sends it, as iDrive does after a skip.
    void update(const std::string& title, unsigned state, const std::string& spotifyArtist = std::string());
    void setPhone(uint32_t address);  // Wireless AA peer (network byte order), zero on USB or disconnect.
    // The real audio-source signal from the ConnectionMaster (MOST 0x03/C03, see car/source_watch.hpp): owned = our
    // Android Auto audio connection (0x1d0) is in the car's connection table. This is the "is Android Auto the source"
    // answer the play-state could only guess at. While it is fed, the pop-up shows whenever Android Auto owns the
    // source (even paused) and stays out of the cluster the instant another source takes it, instead of the pausedMs_
    // timeout that left iDrive's old FM/station list on the wheel. Not fed (no C03 route) -> the old play-state
    // behaviour, unchanged. Any thread, never blocks.
    void setSourceOwned(bool owned);
    // Forget the C03 source signal (session end): drop back to the play-state behaviour until the next C03, so one
    // session's ownership does not carry into the next. Pairs with SourceTracker::reset() in main.
    void clearSourceSignal();
    // One thumb-wheel event (15/02 C30): dir > 0 = up (cursor on Previous), < 0 = down (cursor on Next). With the
    // pop-up closed it opens a new list; while it is up only a cursor change is sent (C03 alone, same list id, as
    // iDrive does), and every event keeps the pop-up up. With a matching playlist, another step past either
    // command scrolls the three rows. A press on a song queues one selection for the worker.
    bool wheelTurn(int dir);  // true if this turn belongs to a playlist row
    // The thumb-wheel press: the row the cursor is on, kPressNone when the pop-up is not up.
    WheelAction wheelPress();
    // The wheel belongs to this list: running, a title to show and a cluster to show it on.
    bool handlesWheel() const;
    bool active() const;        // mode and registry allow sending

    unsigned sent() const;      // lists sent (each C02 + C03 + C01) and cursor moves (C03)
    unsigned refused() const;   // client.send() refusals

private:
    static void* workerStub(void* self);
    void worker();
    bool sendList(uint8_t id, const std::string& title, unsigned cursor, bool cleared, const Bytes* rows = NULL);
    uint32_t playlistPeerLocked(uint32_t now) const;
    void servicePlaylist(SpotifyHud& helper);
    bool sendCursor(uint8_t id, unsigned cursor);
    bool sendOne(uint16_t fkt, const Bytes& payload);
    static void regTramp(const std::vector<most::RegistryEntry>& reg, void* self);
    bool activeLocked() const;
    bool showableLocked(uint32_t now) const;
    void settleTitleLocked(uint32_t now);   // pendingTitle_ -> title_ when the settle rules allow it

    mutable pthread_mutex_t mu_;
    pthread_t thread_;
    most::Client* client_;
    Mode mode_;
    car::MostCluster cluster_;   // from the last registry
    bool haveRegistry_;
    uint16_t dst_;          // where the lists go: the registry's KOMBI, else kKombi
    bool running_, stop_;
    std::string title_;     // the title shown on the cluster (committed once it has settled)
    std::string pendingTitle_;  // the latest title the phone reported (equal to title_ once it is used)
    std::string prevTitle_;     // the title shown before title_: a quick return to it waits for the window
    uint32_t titleSeenAtMs_;    // when pendingTitle_ last changed
    uint32_t titleShownAtMs_;   // when title_ last changed
    uint32_t titleSettleMs_;    // the settle window (0 = every title at once)
    unsigned state_;        // the phone's play state (kState*)
    bool sourceOwned_;      // C03 ConnectionMaster: Android Auto (0x1d0) is in the car's connection table
    bool haveSourceSignal_; // setSourceOwned() has been called at least once (else fall back to play-state only)
    uint32_t pausedAtMs_;   // when it went to paused
    uint32_t pausedMs_;     // how long a pause still counts (NBT_F_KOMBI_LIST_PAUSED_MS)
    uint32_t stoppedAtMs_;  // when it went from playing to stopped (0 = not that)
    uint32_t stoppedMs_;    // how long such a stop still counts as playing (NBT_F_KOMBI_LIST_STOPPED_MS)
    bool shown_;            // a list is on the cluster (sent, not yet cleared)
    bool dirty_;            // a list must go out (wheel step or title change while shown)
    bool cursorDirty_;      // only the cursor changed while shown: C03 with the current id
    unsigned cursor_;       // kRowPrevious or kRowNext
    uint8_t shownId_;       // the id of the list that is up
    uint32_t closeAtMs_;
    uint32_t showMs_;
    uint8_t nextId_;
    uint8_t idStep_;
    unsigned titleUnits_;   // max title length in UTF-16 units (NBT_F_KOMBI_LIST_TITLE_UNITS, default kTitleUnits)
    unsigned sent_, refused_;
    uint32_t tag_;
    uint32_t phone_;
    std::string spotifyArtist_;
    Playlist playlist_;
    int browseIndex_, paintedIndex_;  // -1 = original Previous / current title / Next
    bool playPending_;
};

} // namespace fkombi
} // namespace nbt

#endif
