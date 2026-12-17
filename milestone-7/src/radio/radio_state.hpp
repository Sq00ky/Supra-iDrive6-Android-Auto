// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
// Radio state per tuner (DAB, FM) from tuner and connection master messages and iDrive's CDS record. Pure, no I/O.
#include "radio/cds_tuner.hpp"
#include "radio/most_tuner.hpp"

#include <string.h>
#include <string>
#include <utility>
#include <vector>

namespace nbt {

enum RadioTunerKind { kTunerNone = 0, kTunerDab = 1, kTunerFm = 2 };
enum { kRadioMaxDabNames = 32 };
enum { kPlusWaitMs = 3000 };   // a new text waits this long for its DL+/RT+

// True while a span that began at startMs lasts; survives the ms clock's wrap.
inline bool radioWithin(uint32_t startMs, uint32_t spanMs, uint32_t nowMs) { return nowMs - startMs < spanMs; }

struct TunerContent {
    std::string name, title, artist, text;
    std::vector<uint8_t> slide, logo;
    int slideId, pendingSlide;    // -1 none
    bool tuning;
    uint32_t tuneStartMs;
    bool plusWaiting;             // new text seen, its DL+/RT+ not yet
    uint32_t plusWaitStartMs;
    bool freshStation;            // no text since the station change: the first one starts no wait
    bool spoke;                   // any message since start
    uint32_t id;                  // DAB: SId; FM: PI, or the frequency without PI; 0 unknown
    bool idIsFreq;                // FM: id is the frequency
    uint32_t freqKHz;             // FM
    bool stationFromMost;         // DAB: MOST has reported a station or tuning; CDS no longer fills it
    bool plusFromMost;            // title and artist came from DL+/RT+
    TunerContent()
        : slideId(-1), pendingSlide(-1), tuning(false), tuneStartMs(0), plusWaiting(false), plusWaitStartMs(0),
          freshStation(false), spoke(false), id(0), idIsFreq(false), freqKHz(0), stationFromMost(false),
          plusFromMost(false) {}
};

struct RadioState {
    int audible;                  // -1 no source report yet (C03 or CDS), 0, 1
    int tuner;                    // RadioTunerKind of the audible tuner, kTunerNone before the first one
    bool cmSeen;                  // a valid C03 arrived: MOST owns audible and tuner
    bool slideAnnounceSeen;       // any C44 or DAB station change since start
    TunerContent dab, fm;
    std::vector<std::pair<uint32_t, std::string> > dabNames;   // SId -> station name, newest last
    uint32_t generation;          // bumped on every visible change, or a DL+ that ends a wait
    RadioState() : audible(-1), tuner(kTunerNone), cmSeen(false), slideAnnounceSeen(false), generation(0) {}
};

// NULL when unknown; valid until the next applyMost/applyCds.
inline const std::string* dabNameFor(const RadioState& s, uint32_t sid) {
    for (size_t i = 0; i < s.dabNames.size(); ++i)
        if (s.dabNames[i].first == sid) return &s.dabNames[i].second;
    return NULL;
}

// The tuner the tile shows: the audible one, before the first one the one that spoke, DAB first.
inline int shownTuner(const RadioState& s) {
    if (s.tuner != kTunerNone) return s.tuner;
    return s.dab.spoke ? kTunerDab : (s.fm.spoke ? kTunerFm : kTunerNone);
}

namespace radio_detail {

inline bool setStr(std::string& dst, const std::string& v) {
    if (dst == v) return false;
    dst = v;
    return true;
}

inline bool setFlag(bool& dst, bool v) {
    if (dst == v) return false;
    dst = v;
    return true;
}

inline bool setImg(std::vector<uint8_t>& dst, const uint8_t* img, size_t len) {
    if (dst.size() == len && (len == 0 || memcmp(&dst[0], img, len) == 0)) return false;
    dst.assign(img, img + len);
    return true;
}

inline bool clearImg(std::vector<uint8_t>& dst) {
    if (dst.empty()) return false;
    dst.clear();
    return true;
}

// Drops a station's content except name and tuning, which the caller sets; true when any of it was visible.
inline bool dropContent(TunerContent& t) {
    bool ch = !t.title.empty() || !t.artist.empty() || !t.text.empty();
    t.title.clear();
    t.artist.clear();
    t.text.clear();
    t.plusWaiting = false;
    t.plusFromMost = false;
    t.freshStation = true;
    ch |= clearImg(t.slide);
    ch |= clearImg(t.logo);
    t.slideId = -1;
    t.pendingSlide = -1;
    return ch;
}

inline void textChanged(TunerContent& t, uint32_t nowMs) {
    if (t.text.empty()) return;
    if (t.freshStation) {
        t.freshStation = false;
        return;
    }
    if (t.plusWaiting && radioWithin(t.plusWaitStartMs, kPlusWaitMs, nowMs)) return;
    t.plusWaiting = true;
    t.plusWaitStartMs = nowMs;
}

inline bool setText(TunerContent& t, const std::string& text, uint32_t nowMs) {
    if (!setStr(t.text, text)) return false;
    textChanged(t, nowMs);
    return true;
}

// DL+/RT+ also ends a running wait, even when title and artist stay.
inline bool setPlus(TunerContent& t, const std::string& title, const std::string& artist) {
    bool ch = setStr(t.title, title);
    ch |= setStr(t.artist, artist);
    ch |= setFlag(t.plusWaiting, false);
    t.plusFromMost = true;
    return ch;
}

inline void learnDabName(RadioState& s, uint32_t sid, const std::string& name) {
    for (size_t i = 0; i < s.dabNames.size(); ++i) {
        if (s.dabNames[i].first == sid) {
            s.dabNames.erase(s.dabNames.begin() + i);
            break;
        }
    }
    if (s.dabNames.size() >= kRadioMaxDabNames) s.dabNames.erase(s.dabNames.begin());
    s.dabNames.push_back(std::make_pair(sid, name));
}

// The DAB station by SId and name, from MOST or CDS: another SId drops the old station's content.
inline bool setDabStation(RadioState& s, uint32_t sid, const std::string& name) {
    TunerContent& d = s.dab;
    bool ch = false;
    if (d.id != 0 && d.id != sid) {
        ch |= dropContent(d);
        s.slideAnnounceSeen = true;
    }
    d.id = sid;
    ch |= setStr(d.name, name);
    if (sid != 0 && !name.empty()) learnDabName(s, sid, name);
    return ch;
}

inline bool applyDabStation(RadioState& s, const DabStation& st, uint32_t nowMs) {
    TunerContent& d = s.dab;
    d.stationFromMost = true;
    bool ch = false;
    if (st.tuning) {
        ch |= dropContent(d);
        ch |= setStr(d.name, std::string());
        ch |= setFlag(d.tuning, true);
        d.id = 0;
        d.tuneStartMs = nowMs;
        s.slideAnnounceSeen = true;
        return ch;
    }
    ch |= setDabStation(s, st.sid, st.longName.empty() ? st.shortName : st.longName);
    ch |= setFlag(d.tuning, false);
    return ch;
}

inline bool acceptSlide(const RadioState& s, int id) {
    return id == s.dab.pendingSlide || !s.slideAnnounceSeen || id == s.dab.slideId;
}

// False when the message is not one the state uses or does not decode; ch is set on a visible change.
inline bool applyDab(RadioState& s, uint16_t fkt, const uint8_t* p, size_t n, uint32_t nowMs, bool& ch) {
    TunerContent& d = s.dab;
    switch (fkt) {
    case kMostFktDabStation: {
        DabStation st;
        if (!decodeDabStation(p, n, st)) return false;
        ch |= applyDabStation(s, st, nowMs);
        return true;
    }
    case kMostFktDynamicLabel: {
        std::string text;
        if (!decodeDynamicLabel(p, n, text)) return false;
        ch |= setText(d, text, nowMs);
        return true;
    }
    case kMostFktDlPlus: {
        std::string title, artist;
        if (!decodeDlPlus(p, n, title, artist)) return false;
        ch |= setPlus(d, title, artist);
        return true;
    }
    case kMostFktLogo: {
        const uint8_t* img = NULL;
        size_t len = 0;
        if (decodeLogo(p, n, img, len)) ch |= setImg(d.logo, img, len);
        else if (mostNoLogo(p, n)) ch |= clearImg(d.logo);
        else return false;
        return true;
    }
    case kMostFktSlideAnnounce: {
        if (mostNoSlideshow(p, n)) {
            ch |= clearImg(d.slide);
            d.slideId = -1;
            d.pendingSlide = -1;
        } else {
            const int id = decodeSlideAnnounce(p, n);
            if (id < 0) return false;
            d.pendingSlide = id;
        }
        s.slideAnnounceSeen = true;
        return true;
    }
    case kMostFktSlide: {
        int id = -1;
        const uint8_t* img = NULL;
        size_t len = 0;
        if (!decodeSlide(p, n, id, img, len)) return false;
        if (acceptSlide(s, id)) {
            ch |= setImg(d.slide, img, len);
            d.slideId = id;
            if (id == d.pendingSlide) d.pendingSlide = -1;
        }
        return true;
    }
    default:
        return false;
    }
}

inline bool applyFmStation(RadioState& s, const FmStation& st, uint32_t nowMs) {
    TunerContent& f = s.fm;
    const bool hasPi = st.pi >= 0;
    const std::string* dabName = hasPi ? dabNameFor(s, (uint32_t)st.pi) : NULL;
    const uint32_t oldFreq = f.freqKHz;
    const bool sameFreq = st.freqKHz == f.freqKHz;
    // Same PI on any frequency, or a PI coming or going on the tuner's frequency. A PI station that loses its PI on
    // another frequency cannot be told from a new station, so that is a station change.
    const bool same = f.id == 0 || (hasPi ? f.id == (uint32_t)st.pi || (f.idIsFreq && sameFreq) : sameFreq);
    bool ch = false;
    if (!same) {
        const std::string& name = dabName ? *dabName : st.ps;
        ch |= dropContent(f);
        ch |= setStr(f.name, name);
        ch |= setFlag(f.tuning, name.empty());
        if (name.empty()) f.tuneStartMs = nowMs;
    } else {
        // Same station, or the first since start: the PS may change, the name stays unless the PI has a DAB name.
        if (dabName) ch |= setStr(f.name, *dabName);
        else if (f.name.empty()) ch |= setStr(f.name, st.ps);
        if (!f.name.empty()) ch |= setFlag(f.tuning, false);
    }
    if (hasPi) {
        f.id = (uint32_t)st.pi;
        f.idIsFreq = false;
    } else if (!same || f.id == 0) {
        f.id = st.freqKHz;
        f.idIsFreq = true;
    }
    f.freqKHz = st.freqKHz;
    if (f.name.empty() && f.freqKHz != oldFreq) ch = true;   // the fallback name shows the frequency
    return ch;
}

inline bool applyFm(RadioState& s, uint16_t fkt, const uint8_t* p, size_t n, uint32_t nowMs, bool& ch) {
    TunerContent& f = s.fm;
    switch (fkt) {
    case kMostFktFmStation: {
        FmStation st;
        if (!decodeFmStation(p, n, st)) return false;
        ch |= applyFmStation(s, st, nowMs);
        return true;
    }
    case kMostFktRadioText: {
        std::string text;
        if (!decodeRadioText(p, n, text)) return false;
        ch |= setText(f, text, nowMs);
        return true;
    }
    case kMostFktDlPlus: {
        std::string title, artist;
        if (!decodeDlPlus(p, n, title, artist)) return false;
        ch |= setPlus(f, title, artist);
        return true;
    }
    default:
        return false;
    }
}

// kind == kTunerNone leaves the tuner as it is.
inline bool setAudible(RadioState& s, int audible, int kind) {
    bool ch = false;
    if (s.audible != audible) {
        s.audible = audible;
        ch = true;
    }
    if (kind != kTunerNone && s.tuner != kind) {
        s.tuner = kind;
        s.dab.plusWaiting = s.fm.plusWaiting = false;
        ch = true;
    }
    return ch;
}

inline bool applyConnectionTable(RadioState& s, const uint8_t* p, size_t n, bool& ch) {
    if (!connectionTableValid(p, n)) return false;
    const uint8_t src = audibleTuner(p, n);
    s.cmSeen = true;
    ch |= setAudible(s, src != 0 ? 1 : 0, src == 0 ? kTunerNone : (mostIsDabSource(src) ? kTunerDab : kTunerFm));
    return true;
}

}  // namespace radio_detail

// DAB messages change only s.dab, FM messages only s.fm; C03 picks the audible tuner. True on a visible change.
inline bool applyMost(RadioState& s, uint8_t fblock, uint16_t fkt, const uint8_t* p, size_t n, uint32_t nowMs) {
    bool ch = false;
    if (fblock == kMostFBlockDabTuner) {
        if (!radio_detail::applyDab(s, fkt, p, n, nowMs, ch)) return false;
        ch |= radio_detail::setFlag(s.dab.spoke, true);
    } else if (fblock == kMostFBlockFmTuner) {
        if (!radio_detail::applyFm(s, fkt, p, n, nowMs, ch)) return false;
        ch |= radio_detail::setFlag(s.fm.spoke, true);
    } else if (fblock == kMostFBlockConnectionMaster && fkt == kMostFktConnectionTable) {
        if (!radio_detail::applyConnectionTable(s, p, n, ch)) return false;
    } else {
        return false;
    }
    if (ch) ++s.generation;
    return ch;
}

// iDrive's CDS data only fills what MOST has not reported yet; MOST always wins. True on a visible change.
inline bool applyCds(RadioState& s, const CdsTuner& c) {
    const bool dab = c.src == "DAB";
    bool ch = false;
    if (!s.cmSeen) {
        if (dab) ch |= radio_detail::setAudible(s, 1, kTunerDab);
        else if (c.src == "FM") ch |= radio_detail::setAudible(s, 1, kTunerFm);
        // Empty or anything else iDrive can play (USB, BT, CD, AUX, AM): the tuner is not the audible source. Kind
        // kTunerNone keeps what the tuner last showed, so a paused DAB tile keeps its station name.
        else ch |= radio_detail::setAudible(s, 0, kTunerNone);
    }
    TunerContent& d = s.dab;
    // MOST tuning also sets stationFromMost. Without SId, or with no name for the same SId, CDS keeps the station.
    if (dab && !d.stationFromMost && !(c.sid == 0 && d.id != 0)) {
        if (!(c.station.empty() && c.sid != 0 && c.sid == d.id))
            ch |= radio_detail::setDabStation(s, c.sid, c.station);
        if (!d.plusFromMost) {
            ch |= radio_detail::setStr(d.title, c.title);
            ch |= radio_detail::setStr(d.artist, c.artist);
        }
    }
    if (ch) ++s.generation;
    return ch;
}

}  // namespace nbt
