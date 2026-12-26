// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// See f_kombi_list.hpp.
#include "cluster/f_kombi_list.hpp"

#include "most/client.hpp"
#include "most/ids.hpp"
#include "most/msg.hpp"
#include "nbt_env.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

namespace nbt {
namespace fkombi {

namespace {

uint32_t nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000);
}

void put16(Bytes& b, uint16_t v) { b.push_back((uint8_t)(v >> 8)); b.push_back((uint8_t)v); }

void putRow(Bytes& b, uint16_t row, uint8_t id, uint8_t kind, uint8_t flag, uint16_t q, const Bytes& text,
            uint8_t action) {
    put16(b, row);
    b.push_back(id);
    b.push_back(kind);
    b.push_back(flag);
    put16(b, q);
    b.insert(b.end(), text.begin(), text.end());
    b.push_back(0);
    b.push_back(0);
    b.push_back(action);
}

void putTerminator(Bytes& b, uint8_t id) {
    static const uint8_t tail[] = {0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0xff};
    b.push_back(0xff);
    b.push_back(0xff);
    b.push_back(id);
    b.insert(b.end(), tail, tail + sizeof(tail));
}

} // namespace

Bytes utf16be(const std::string& s, unsigned maxUnits) {
    Bytes o;
    size_t i = 0;
    while (i < s.size()) {
        const uint8_t c = (uint8_t)s[i];
        uint32_t cp = 0xFFFD;
        size_t n = 1;
        if (c < 0x80) cp = c;
        else if ((c & 0xE0) == 0xC0) { n = 2; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { n = 3; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { n = 4; cp = c & 0x07; }
        if (n > 1) {
            if (i + n > s.size()) { cp = 0xFFFD; n = 1; }
            else {
                for (size_t k = 1; k < n; ++k) {
                    const uint8_t d = (uint8_t)s[i + k];
                    if ((d & 0xC0) != 0x80) { cp = 0xFFFD; n = 1; break; }
                    cp = (cp << 6) | (d & 0x3F);
                }
                // Only Unicode scalar values: no overlong forms, no UTF-8-encoded surrogates, nothing above
                // U+10FFFF. Anything else would come out as a lone or bogus surrogate, and the KOMBI drops a list
                // it does not like without a word.
                static const uint32_t kMin[5] = {0, 0, 0x80, 0x800, 0x10000};
                if (n > 1 && (cp < kMin[n] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))) cp = 0xFFFD;
            }
        }
        i += n;
        const unsigned units = cp >= 0x10000 ? 2 : 1;
        if (maxUnits && o.size() / 2 + units > maxUnits) break;
        if (cp >= 0x10000) {
            cp -= 0x10000;
            put16(o, (uint16_t)(0xD800 | (cp >> 10)));
            put16(o, (uint16_t)(0xDC00 | (cp & 0x3FF)));
        } else {
            if (cp == 0) cp = 0xFFFD;   // a NUL would end the row's text early
            put16(o, (uint16_t)cp);
        }
    }
    return o;
}

Bytes rowsPayload(uint8_t id, const std::string& title, unsigned maxUnits) {
    Bytes b(3, 0);
    const Bytes none;
    putRow(b, kRowPrevious, id, 0x03, 0x00, 0x0100, none, 0x02);
    putRow(b, kRowTitle, id, 0x02, 0x01, 0x0100, utf16be(title, maxUnits), 0x00);
    putRow(b, kRowNext, id, 0x03, 0x00, 0x0200, none, 0x01);
    putTerminator(b, id);
    return b;
}

// Virtual order: earlier tracks, Previous, current track, Next, later tracks. Keep the C02/C03/C01 layout and
// three rows from the car capture. At the ends of the window the cursor can move onto the first or last row.
Bytes playlistRows(uint8_t id, const Playlist& list, unsigned index, unsigned maxUnits, unsigned& cursor) {
    const unsigned selected = index < list.current ? index : index + 2;
    unsigned first = selected ? selected - 1 : 0;
    if (first >= list.titles.size()) first = (unsigned)list.titles.size() - 1;
    cursor = selected - first + 1;
    Bytes b(3, 0);
    for (unsigned row = 1; row <= kRows; ++row) {
        const unsigned pos = first + row - 1;
        if (pos == list.current)
            putRow(b, row, id, 0x03, 0x00, 0x0100, Bytes(), 0x02);
        else if (pos == list.current + 2)
            putRow(b, row, id, 0x03, 0x00, 0x0200, Bytes(), 0x01);
        else {
            const unsigned i = pos < list.current ? pos : pos == list.current + 1 ? list.current : pos - 2;
            putRow(b, row, id, 0x02, i == list.current ? 0x01 : 0x00, 0x0100,
                   utf16be(list.titles[i], maxUnits), 0x00);
        }
    }
    putTerminator(b, id);
    return b;
}

Bytes clearedRowsPayload(uint8_t id) {
    Bytes b(3, 0);
    putTerminator(b, id);
    return b;
}

Bytes cursorPayload(uint8_t id, unsigned cursorRow) {
    Bytes b;
    b.push_back(id);
    put16(b, kRows);
    put16(b, 0);
    put16(b, (uint16_t)cursorRow);
    return b;
}

Bytes headerPayload(uint8_t id, bool cleared) {
    Bytes b(14, 0);
    b[0] = id;
    if (!cleared) {
        b[1] = 0x03;
        b[11] = 0x04;
        b[12] = 0x04;
        b[13] = 0x03;
    }
    return b;
}

FKombiList::FKombiList()
    : client_(NULL), mode_(kModeOff), haveRegistry_(false), dst_(kKombi), running_(false), stop_(false),
      titleSeenAtMs_(0), titleShownAtMs_(0), titleSettleMs_(kDefaultTitleSettleMs), state_(0),
      sourceOwned_(false), haveSourceSignal_(false),
      pausedAtMs_(0), pausedMs_(kDefaultPausedMs), stoppedAtMs_(0), stoppedMs_(kDefaultStoppedMs), shown_(false),
      dirty_(false), cursorDirty_(false), cursor_(kRowNext),
      shownId_(0), closeAtMs_(0),
      showMs_(kDefaultShowMs), nextId_(kDefaultFirstId), idStep_(1), titleUnits_(kTitleUnits), sent_(0), refused_(0), tag_(0),
      phone_(0), browseIndex_(-1), paintedIndex_(-1), playPending_(false) {
    pthread_mutex_init(&mu_, NULL);
}

FKombiList::~FKombiList() {
    stop();
    pthread_mutex_destroy(&mu_);
}

FKombiList::Mode FKombiList::modeFromEnv() {
    const int f = envFlag("NBT_F_KOMBI_LIST");
    return f == 1 ? kModeOn : f == 0 ? kModeOff : kModeAuto;
}

const char* FKombiList::modeName(Mode m) { return m == kModeOn ? "on" : m == kModeOff ? "off" : "auto"; }

bool FKombiList::attach(most::Client& client, Mode mode) {
    if (mode == kModeOff) return false;
    if (!client.allowStatus(kFBlock, kInst) || !client.addRegistryListener(&FKombiList::regTramp, this)) {
        printf("[FKombiList] the MOST client refused CA/00 sends or the registry listener (too many, or already "
               "started)\n");
        return false;
    }
    client_ = &client;
    mode_ = mode;
    return true;
}

void FKombiList::regTramp(const std::vector<most::RegistryEntry>& reg, void* self) {
    static_cast<FKombiList*>(self)->onRegistry(reg);
}

void FKombiList::onRegistry(const std::vector<most::RegistryEntry>& reg) {
    const car::MostCluster c = car::mostCluster(reg);
    pthread_mutex_lock(&mu_);
    const bool first = !haveRegistry_;
    const bool changed = first || c.kombi != cluster_.kombi || c.mediaList != cluster_.mediaList;
    cluster_ = c;
    haveRegistry_ = true;
    if (c.kombi) dst_ = c.kombi;
    const bool now = activeLocked();
    const Mode mode = mode_;
    pthread_mutex_unlock(&mu_);
    if (!changed) return;
    char kombi[8] = "none", list[8] = "none";
    if (c.kombi) snprintf(kombi, sizeof(kombi), "%04X", c.kombi);
    if (c.mediaList) snprintf(list, sizeof(list), "%04X", c.mediaList);
    printf("[FKombiList] registry: KOMBI on MOST (82/00) %s, iDrive's cluster list (CA/00) %s -> %s%s\n", kombi, list,
           now ? "on" : "off",
           mode == kModeOn ? " (NBT_F_KOMBI_LIST=1)" : now ? " (auto)" : " (auto: not a MOST cluster with this list)");
}

bool FKombiList::activeLocked() const {
    return mode_ == kModeOn || (mode_ == kModeAuto && cluster_.hasMediaList());
}

bool FKombiList::active() const {
    pthread_mutex_lock(&mu_);
    const bool a = activeLocked();
    pthread_mutex_unlock(&mu_);
    return a;
}

bool FKombiList::start() {
    pthread_mutex_lock(&mu_);
    const bool already = running_;
    pthread_mutex_unlock(&mu_);
    if (!client_ || already) return false;
    const char* e = getenv("NBT_F_KOMBI_LIST_SHOW_MS");
    if (e && *e) {
        const long v = strtol(e, NULL, 10);
        showMs_ = v < 500 ? 500 : v > 30000 ? 30000 : (uint32_t)v;
    }
    e = getenv("NBT_F_KOMBI_LIST_ID");
    if (e && *e) nextId_ = (uint8_t)strtoul(e, NULL, 16);
    e = getenv("NBT_F_KOMBI_LIST_ID_STEP");
    if (e && *e) idStep_ = (uint8_t)strtoul(e, NULL, 10);
    e = getenv("NBT_F_KOMBI_LIST_TITLE_UNITS");
    if (e && *e) {
        const long v = strtol(e, NULL, 10);
        titleUnits_ = v < 1 ? 1 : v > kMaxTitleUnits ? (unsigned)kMaxTitleUnits : (unsigned)v;
    }
    e = getenv("NBT_F_KOMBI_LIST_PAUSED_MS");
    if (e && *e) {
        const long v = strtol(e, NULL, 10);
        pausedMs_ = v < 0 ? 0 : v > 3600000 ? 3600000 : (uint32_t)v;
    }
    e = getenv("NBT_F_KOMBI_LIST_STOPPED_MS");
    if (e && *e) {
        const long v = strtol(e, NULL, 10);
        stoppedMs_ = v < 0 ? 0 : v > 10000 ? 10000 : (uint32_t)v;
    }
    e = getenv("NBT_F_KOMBI_LIST_TITLE_SETTLE_MS");
    if (e && *e) {
        const long v = strtol(e, NULL, 10);
        titleSettleMs_ = v < 0 ? 0 : v > 5000 ? 5000 : (uint32_t)v;
    }
    pthread_mutex_lock(&mu_);
    stop_ = false;
    running_ = true;
    pthread_mutex_unlock(&mu_);
    if (pthread_create(&thread_, NULL, &FKombiList::workerStub, this) != 0) {
        pthread_mutex_lock(&mu_);
        running_ = false;
        pthread_mutex_unlock(&mu_);
        printf("[FKombiList] cannot start the worker\n");
        return false;
    }
    printf("[FKombiList] started (EXPERIMENTAL, #434), mode %s: CA/00 Status to the KOMBI from our own MOST address, "
           "pop-up %u ms, first list id %02x, id step %u, title units %u, paused for %u ms, title settle %u ms, stop between tracks %u ms\n",
           modeName(mode_), (unsigned)showMs_, nextId_, (unsigned)idStep_, titleUnits_, (unsigned)pausedMs_,
           (unsigned)titleSettleMs_, (unsigned)stoppedMs_);
    return true;
}

void FKombiList::stop() {
    pthread_mutex_lock(&mu_);
    const bool running = running_;
    stop_ = true;
    pthread_mutex_unlock(&mu_);
    if (!running) return;
    pthread_join(thread_, NULL);
    pthread_mutex_lock(&mu_);
    running_ = false;
    pthread_mutex_unlock(&mu_);
}

void FKombiList::setPhone(uint32_t address) {
    pthread_mutex_lock(&mu_);
    phone_ = address;
    playlist_ = Playlist();
    playPending_ = false;
    pthread_mutex_unlock(&mu_);
}

void FKombiList::update(const std::string& title, unsigned state, const std::string& spotifyArtist) {
    pthread_mutex_lock(&mu_);
    if (title != pendingTitle_ || spotifyArtist != spotifyArtist_ || state != kStatePlaying) {
        playlist_ = Playlist();
        playPending_ = false;
    }
    spotifyArtist_ = spotifyArtist;
    if (state == kStatePaused && state_ != kStatePaused) pausedAtMs_ = nowMs();   // the window starts at the pause
    if (state == kStateStopped && state_ == kStatePlaying) stoppedAtMs_ = nowMs() | 1u;   // between tracks?
    else if (state != kStateStopped) stoppedAtMs_ = 0;
    state_ = state;
    if (title != pendingTitle_) {
        pendingTitle_ = title;
        titleSeenAtMs_ = nowMs();   // a held change waits from here; the worker takes it once it has held
    }
    settleTitleLocked(nowMs());     // a new title goes up now, not at the worker's next tick
    pthread_mutex_unlock(&mu_);
}

void FKombiList::setSourceOwned(bool owned) {
    pthread_mutex_lock(&mu_);
    if (!owned) { playlist_ = Playlist(); playPending_ = false; }
    sourceOwned_ = owned;
    haveSourceSignal_ = true;
    pthread_mutex_unlock(&mu_);
}

void FKombiList::clearSourceSignal() {
    pthread_mutex_lock(&mu_);
    sourceOwned_ = false;
    haveSourceSignal_ = false;
    pthread_mutex_unlock(&mu_);
}

// Something to show: a title, and Android Auto is the source. With the C03 source signal (setSourceOwned) we know that
// for real: show whenever Android Auto owns the source, even paused, and never while another source has it. Without
// it (no C03 route) the daemon can only guess from the phone's play-state - playing, or paused for less than
// pausedMs_ - because a pick of another source in the iDrive menu just shows up as a pause.
bool FKombiList::showableLocked(uint32_t now) const {
    if (title_.empty()) return false;
    if (haveSourceSignal_) {
        if (!sourceOwned_) return false;              // another source owns the speakers: leave the list to iDrive
        if (state_ == kStatePlaying) return true;
        if (state_ == kStatePaused) return true;      // owned + paused: still show on the wheel, no pausedMs_ timeout
        if (state_ == kStateStopped)                  // Spotify's stop between tracks, the next one comes
            return stoppedAtMs_ != 0 && (int32_t)(now - stoppedAtMs_) < (int32_t)stoppedMs_;
        return false;                                 // owned but nothing playing yet
    }
    if (state_ == kStatePlaying) return true;
    if (state_ == kStateStopped)   // straight after playing: Spotify's stop between tracks, the next one comes
        return stoppedAtMs_ != 0 && (int32_t)(now - stoppedAtMs_) < (int32_t)stoppedMs_;   // signed: the stamp's | 1u can be 1 ms ahead
    return state_ == kStatePaused && (uint32_t)(now - pausedAtMs_) < pausedMs_;
}
// The title settle rules (kDefaultTitleSettleMs). A new title is used at once, except two changes that must hold for
// the window first: an empty title (a gap between tracks; the last title stays up through it) and a return to the
// title shown just before, within the window after it went away (the phone sends the old title again for a moment
// during a skip). Neither waits longer than the window.
void FKombiList::settleTitleLocked(uint32_t now) {
    if (title_ == pendingTitle_) return;
    const bool held = titleSettleMs_ > 0 &&
                      (pendingTitle_.empty() ||
                       (pendingTitle_ == prevTitle_ && (uint32_t)(now - titleShownAtMs_) < titleSettleMs_));
    if (held && (uint32_t)(now - titleSeenAtMs_) < titleSettleMs_) return;
    prevTitle_ = title_;
    title_ = pendingTitle_;
    titleShownAtMs_ = now;
    if (shown_) dirty_ = true;   // iDrive re-sends the open pop-up with the new title (round 2, step 4)
}

bool FKombiList::wheelTurn(int dir) {
    if (dir == 0) return false;
    pthread_mutex_lock(&mu_);
    const uint32_t now = nowMs();
    if (running_ && !playPending_ && activeLocked() && showableLocked(now)) {
        const unsigned row = dir > 0 ? kRowPrevious : kRowNext;
        if (shown_ && playlist_.fresh(now) && (browseIndex_ >= 0 || cursor_ == row)) {
            // C30 values on F-series are signed movements, including repeated values. Reversing to the
            // current song returns to the adjacent command, keeping both original shortcuts reachable.
            const int current = (int)playlist_.current;
            const int from = browseIndex_ >= 0 ? browseIndex_ : current;
            int to = from - dir;
            if (to < 0) to = 0;
            if (to >= (int)playlist_.titles.size()) to = (int)playlist_.titles.size() - 1;
            if ((from < current && to >= current) || (from > current && to <= current)) to = current;
            if (to != from) {
                browseIndex_ = to == current ? -1 : to;
                dirty_ = true;
            }
        } else if (browseIndex_ < 0) {
            if (!shown_) dirty_ = true;
            else if (row != cursor_) cursorDirty_ = true;
            cursor_ = row;
        }
        closeAtMs_ = now + showMs_;
    }
    const bool browsing = browseIndex_ >= 0 || paintedIndex_ >= 0;
    pthread_mutex_unlock(&mu_);
    return browsing;
}

FKombiList::WheelAction FKombiList::wheelPress() {
    pthread_mutex_lock(&mu_);
    WheelAction a = kPressNone;
    if (browseIndex_ >= 0 || paintedIndex_ >= 0) {
        const uint32_t now = nowMs();
        if (shown_ && !dirty_ && !playPending_ && browseIndex_ == paintedIndex_ &&
            playlist_.fresh(now) && playlistPeerLocked(now) && (int32_t)(now - closeAtMs_) < 0) {
            playPending_ = true;
            a = kPressPlaylist;
        }
    } else if (shown_ || dirty_) {
        a = cursor_ == kRowPrevious ? kPressPrevious : kPressNext;
        closeAtMs_ = nowMs() + showMs_;   // a press keeps the pop-up up, as on iDrive's list
    }
    pthread_mutex_unlock(&mu_);
    return a;
}

bool FKombiList::handlesWheel() const {
    pthread_mutex_lock(&mu_);
    const bool h = running_ && activeLocked() && showableLocked(nowMs());
    pthread_mutex_unlock(&mu_);
    return h;
}

unsigned FKombiList::sent() const {
    pthread_mutex_lock(&mu_);
    const unsigned n = sent_;
    pthread_mutex_unlock(&mu_);
    return n;
}

unsigned FKombiList::refused() const {
    pthread_mutex_lock(&mu_);
    const unsigned n = refused_;
    pthread_mutex_unlock(&mu_);
    return n;
}

void* FKombiList::workerStub(void* self) {
    static_cast<FKombiList*>(self)->worker();
    return NULL;
}

bool FKombiList::sendOne(uint16_t fkt, const Bytes& payload) {
    most::Msg m;
    m.txType = 0;
    m.varTag = 1;
    m.varVal = 0;
    pthread_mutex_lock(&mu_);
    m.dst = dst_;
    pthread_mutex_unlock(&mu_);
    m.src = 0;   // the client uses its registered address
    m.fblock = kFBlock;
    m.inst = kInst;
    m.fkt = fkt;
    m.opType = most::kOpStatus;
    m.hdrTag = ++tag_;
    m.data = payload;
    return client_->send(m);
}

// A cursor move on the list that is up: C03 alone, the list's own id (iDrive, round 1: list 06, cursor 3 -> 1).
bool FKombiList::sendCursor(uint8_t id, unsigned cursor) {
    const bool ok = sendOne(kFktCursor, cursorPayload(id, cursor));
    pthread_mutex_lock(&mu_);
    if (ok) ++sent_;
    else ++refused_;
    const unsigned s = sent_, r = refused_;
    pthread_mutex_unlock(&mu_);
    printf("[FKombiList] list %02x: cursor -> %s%s (%u sent, %u refused)\n", id,
           cursor == kRowPrevious ? "Previous" : "Next", ok ? "" : " - REFUSED by the client", s, r);
    return ok;
}

// One update the way iDrive sends it: C02, C03, C01, same id.
bool FKombiList::sendList(uint8_t id, const std::string& title, unsigned cursor, bool cleared, const Bytes* rows) {
    const bool ok = sendOne(kFktRows, rows ? *rows : cleared ? clearedRowsPayload(id) : rowsPayload(id, title, titleUnits_)) &&
                    sendOne(kFktCursor, cursorPayload(id, cleared ? 0 : cursor)) &&
                    sendOne(kFktHeader, headerPayload(id, cleared));
    pthread_mutex_lock(&mu_);
    if (ok) ++sent_;
    else ++refused_;
    const unsigned s = sent_, r = refused_;
    pthread_mutex_unlock(&mu_);
    if (cleared)
        printf("[FKombiList] list %02x cleared%s (%u sent, %u refused)\n", id, ok ? "" : " - REFUSED by the client", s, r);
    else if (rows)
        printf("[FKombiList] playlist %02x: cursor %u%s\n", id, cursor, ok ? "" : " - REFUSED by the client");
    else
        printf("[FKombiList] list %02x: cursor %s, title '%s'%s (%u sent, %u refused)\n", id,
               cursor == kRowPrevious ? "Previous" : "Next", title.c_str(), ok ? "" : " - REFUSED by the client", s, r);
    return ok;
}

uint32_t FKombiList::playlistPeerLocked(uint32_t now) const {
    return !stop_ && activeLocked() && showableLocked(now) && state_ == kStatePlaying &&
           !spotifyArtist_.empty() && title_ == pendingTitle_ ? phone_ : 0;
}

// Keep all UDP work on the existing 50 ms worker. A new snapshot must never change what a press means on
// a currently visible row. Dismiss the browser on a change or expiry and let the next turn reopen normally.
void FKombiList::servicePlaylist(SpotifyHud& helper) {
    pthread_mutex_lock(&mu_);
    const uint32_t peer = playlistPeerLocked(nowMs());
    pthread_mutex_unlock(&mu_);
    Playlist next;
    const bool received = helper.poll(peer, nowMs(), next);
    pthread_mutex_lock(&mu_);
    const uint32_t now = nowMs();
    if (!peer || peer != playlistPeerLocked(now)) playlist_ = Playlist();
    else if (received) {
        const bool match = next.fresh(now) && next.titles[next.current] == title_ && next.artist == spotifyArtist_;
        const bool unchanged = next.generation == playlist_.generation && next.current == playlist_.current &&
                               next.titles == playlist_.titles;
        if (match && (browseIndex_ < 0 || unchanged)) playlist_ = next;
        else playlist_ = Playlist();
    }
    if (playPending_) {
        playPending_ = false;
        if (shown_ && browseIndex_ >= 0 && browseIndex_ == paintedIndex_ && playlist_.fresh(now)) {
            const Playlist choice = playlist_;
            const unsigned index = (unsigned)browseIndex_;
            playlist_ = Playlist();
            pthread_mutex_unlock(&mu_);
            const bool ok = helper.play(choice, index, now);
            printf("[FKombiList] playlist selection %s\n", ok ? "sent to the phone" : "dropped");
            return;
        }
    }
    pthread_mutex_unlock(&mu_);
}

void FKombiList::worker() {
    SpotifyHud helper(getenv("NBT_SPOTIFY_PSK"));
    for (;;) {
        if (helper.enabled()) servicePlaylist(helper);
        pthread_mutex_lock(&mu_);
        const bool stopping = stop_;
        const uint32_t now = nowMs();
        bool send = false, clear = false, move = false;
        std::string title;
        unsigned cursor = cursor_;
        uint8_t id = 0;
        int target = -1;
        Bytes rows;
        settleTitleLocked(now);     // a held change (old title back, empty title) goes up once it has held
        if (stopping || !showableLocked(now) || !activeLocked() || (browseIndex_ >= 0 && !playlist_.fresh(now))) {
            clear = shown_;
            dirty_ = cursorDirty_ = false;
        } else if (dirty_) {
            send = true;
            dirty_ = cursorDirty_ = false;
            title = title_;
        } else if (cursorDirty_) {
            move = shown_;
            cursorDirty_ = false;
            id = shownId_;
        } else if (shown_ && (int32_t)(now - closeAtMs_) >= 0) {
            clear = true;
        }
        if (send || clear) {
            id = nextId_;
            nextId_ = (uint8_t)(nextId_ + idStep_);
        }
        if (send && browseIndex_ >= 0) {
            target = browseIndex_;
            rows = playlistRows(id, playlist_, target, titleUnits_, cursor);
        }
        if (clear) {
            shown_ = false;
            browseIndex_ = paintedIndex_ = -1;
            playPending_ = false;
        }
        pthread_mutex_unlock(&mu_);
        if (send) {
            // Up only once all three went out. A partial list (C02 without C03 / C01, e.g. the link dropped
            // half-way) is followed by a cleared one, so the KOMBI is not left with half a list and a press does not
            // act on a pop-up the driver never saw.
            const bool ok = sendList(id, title, cursor, false, rows.empty() ? NULL : &rows);
            pthread_mutex_lock(&mu_);
            shown_ = ok;
            paintedIndex_ = ok ? target : -1;
            if (!ok) { browseIndex_ = -1; playPending_ = false; }
            if (ok) shownId_ = id;
            const uint8_t clearId = nextId_;
            if (!ok) nextId_ = (uint8_t)(nextId_ + idStep_);
            pthread_mutex_unlock(&mu_);
            if (!ok) sendList(clearId, std::string(), 0, true);
        } else if (clear) {
            sendList(id, title, cursor, true);
        } else if (move) {
            sendCursor(id, cursor);
        }
        if (stopping) break;
        usleep(50 * 1000);
    }
}

} // namespace fkombi
} // namespace nbt
