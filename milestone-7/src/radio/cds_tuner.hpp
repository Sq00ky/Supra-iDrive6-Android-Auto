// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
// Tuner record from the iDrive app to the daemon and the merge of the two CDS properties. Pure, no I/O.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

namespace nbt {

enum { kCdsTunerRecordMax = 480 };

struct CdsTuner {
    std::string src, play;
    uint32_t sid;
    std::string station, title, artist;
    CdsTuner() : sid(0) {}
};

inline uint32_t cdsSidFromObjId(const std::string& objId) {
    if (objId.empty() || objId.size() > 9) return 0;
    for (size_t i = 0; i < objId.size(); i++)
        if (objId[i] < '0' || objId[i] > '9') return 0;
    return (uint32_t)strtoul(objId.c_str(), NULL, 10);
}

inline std::string cdsTunerClean(const std::string& s) {
    std::string r = s;
    for (size_t i = 0; i < r.size(); i++)
        if ((unsigned char)r[i] < 0x20) r[i] = ' ';
    return r;
}

// Shortens s by at least excess bytes (or to empty) without ending inside a UTF-8 sequence; returns the bytes removed.
inline size_t cdsTunerCut(std::string& s, size_t excess) {
    const size_t was = s.size();
    size_t n = excess >= was ? 0 : was - excess;
    while (n > 0 && n < was && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    s.erase(n);
    return was - n;
}

inline std::string cdsTunerRecord(const CdsTuner& t) {
    std::string src = cdsTunerClean(t.src), play = cdsTunerClean(t.play);
    std::string station = cdsTunerClean(t.station), title = cdsTunerClean(t.title), artist = cdsTunerClean(t.artist);
    char sid[16];
    snprintf(sid, sizeof(sid), "%lu", (unsigned long)t.sid);
    const size_t total = strlen("tuner\nsrc=\nplay=\nsid=\nstation=\ntitle=\nartist=\n") + src.size() + play.size() +
                         strlen(sid) + station.size() + title.size() + artist.size();
    if (total > (size_t)kCdsTunerRecordMax) {
        const size_t over = total - kCdsTunerRecordMax;
        const size_t cut = cdsTunerCut(artist, over);
        if (cut < over) cdsTunerCut(title, over - cut);
    }
    std::string r = "tuner\n";
    r += "src=" + src + "\n";
    r += "play=" + play + "\n";
    r += std::string("sid=") + sid + "\n";
    r += "station=" + station + "\n";
    r += "title=" + title + "\n";
    r += "artist=" + artist + "\n";
    return r;
}

inline bool parseCdsTunerRecord(const char* text, CdsTuner& out) {
    if (!text || strncmp(text, "tuner\n", 6) != 0) return false;
    out = CdsTuner();
    const char* p = text + 6;
    while (*p) {
        const char* e = strchr(p, '\n');
        const size_t len = e ? (size_t)(e - p) : strlen(p);
        const char* eq = (const char*)memchr(p, '=', len);
        if (eq) {
            const std::string key(p, eq - p), val(eq + 1, len - (eq + 1 - p));
            if (key == "src") out.src = val;
            else if (key == "play") out.play = val;
            else if (key == "sid") out.sid = (uint32_t)strtoul(val.c_str(), NULL, 10);
            else if (key == "station") out.station = val;
            else if (key == "title") out.title = val;
            else if (key == "artist") out.artist = val;
        }
        if (!e) break;
        p = e + 1;
    }
    return true;
}

// A meta belongs to the source known when it arrived; a changed source drops it until the next meta().
// Only DAB carries texts; FM names are never used.
class CdsTunerMerge {
public:
    CdsTunerMerge() : haveSource_(false) {}

    void source(const std::string& src, const std::string& play, const std::string& objId) {
        if (haveSource_ && (src != src_ || objId != objId_)) {
            metaSrc_.clear();
            station_.clear();
            title_.clear();
            artist_.clear();
        }
        haveSource_ = true;
        src_ = src;
        play_ = play;
        objId_ = objId;
    }

    void meta(const std::string& src, const std::string& station, const std::string& title,
              const std::string& artist) {
        metaSrc_ = src;
        station_ = station;
        title_ = title;
        artist_ = artist;
    }

    bool hasSource() const { return haveSource_; }

    CdsTuner current() const {
        CdsTuner t;
        t.src = src_;
        t.play = play_;
        t.sid = cdsSidFromObjId(objId_);
        if (src_ == "DAB" && metaSrc_ == src_) {
            t.station = station_;
            t.title = title_;
            t.artist = artist_;
        }
        return t;
    }

private:
    bool haveSource_;
    std::string src_, play_, objId_, metaSrc_, station_, title_, artist_;
};

}  // namespace nbt
