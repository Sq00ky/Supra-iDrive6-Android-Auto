// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace aa_cluster {

enum {
    Port = 34980,
    HeaderSize = 24,
    MaxPayload = 512 * 1024,
    MaxCardPayload = 768 * 1024,   // a Card (track + album art); also the player's receive buffer
    MaxConfig = 64 * 1024,
    QueueSize = 256,
    QueueBytes = 4 * 1024 * 1024
};
// Card (media card, media_card.hpp): the track to draw instead of the map, see card_header() below.
// Temps (the temperatures page, temps_card.hpp): the three values to draw instead of the map, see temps_payload().
enum Kind { Reset = 1, Video = 2, Stop = 3, Card = 4, Temps = 5, Guidance = 6 };
// Optional byte after the v1 greeting. Advertise the extended protocol
// separately from the pre-1.9.133 player (0x47, which used kind 5 for turns).
enum { GuidanceCapability = 0x48, YieldToFactory = 0x100 };
enum { CardHeaderSize = 28, CardTextMax = 159, TempsPayloadSize = 8 };

// The only direction values produced by kombiDirection(), plus 0 to clear.
inline bool valid_turn(uint64_t d) {
    return d <= 10 || d == 14 || d == 15 || d == 25 || d == 26 || d == 28 ||
           d == 29 || d == 32 || d == 33 || d == 37 || d == 38;
}

inline uint32_t be32(const uint8_t* bytes) {
    return uint32_t(bytes[0]) << 24 | uint32_t(bytes[1]) << 16 | uint32_t(bytes[2]) << 8 | bytes[3];
}

inline void put32(uint8_t* bytes, uint32_t value) {
    bytes[0] = value >> 24;
    bytes[1] = value >> 16;
    bytes[2] = value >> 8;
    bytes[3] = value;
}

inline uint64_t be64(const uint8_t* bytes) {
    return uint64_t(be32(bytes)) << 32 | be32(bytes + 4);
}

// Loopback packets use a fixed, big-endian header: magic "ACP1", kind, epoch,
// payload length, then the 64-bit presentation timestamp. Reset/Stop have no
// payload. Reset uses the timestamp slot for the map profile (zero = automatic).
inline void header(uint8_t* bytes, unsigned kind, unsigned epoch, unsigned length, uint64_t pts) {
    put32(bytes, 0x41435031);
    put32(bytes + 4, kind);
    put32(bytes + 8, epoch);
    put32(bytes + 12, length);
    put32(bytes + 16, pts >> 32);
    put32(bytes + 20, uint32_t(pts));
}

inline bool valid_header(const uint8_t* bytes) {
    const unsigned kind = be32(bytes + 4);
    const unsigned length = be32(bytes + 12);
    return be32(bytes) == 0x41435031 && kind >= Reset && kind <= Guidance &&
           (kind == Video ? (length > 0 && length <= MaxPayload)
            : kind == Guidance ? (length == 0 && (valid_turn(be64(bytes + 16)) || be64(bytes + 16) == YieldToFactory))
            : kind == Card ? (length >= CardHeaderSize && length <= MaxCardPayload)
            : kind == Temps ? length == TempsPayloadSize : length == 0);
}

// Card payload: u8 version (1), u8 style (1 minimal, 2 square art), u16 0, u32 position ms, u32 duration ms,
// u32 art id (0 = no art; the player keeps the decoded art of the last id), u32 art bytes (0 = same art as before),
// u16 title, artist, album lengths, u16 0, then the three UTF-8 strings and the art bytes (the phone's JPEG/PNG).
inline unsigned card_put16(uint8_t* b, unsigned v) { b[0] = uint8_t(v >> 8); b[1] = uint8_t(v); return 2; }
inline unsigned card_be16(const uint8_t* b) { return unsigned(b[0]) << 8 | b[1]; }
// The media card's grace period: true while a "not playing" gap that began at `since` (0 = no gap yet; set here) is
// shorter than hold_ms. Signed difference, and `since` is never 0 once set: an earlier (now | 1) start read as a gap
// about 49 days long whenever the millisecond clock was even, so half of all track skips hid the card at once.
inline bool card_gap_holds(uint32_t now, uint32_t& since, uint32_t hold_ms) {
    if (!since) since = now ? now : 1u;
    return int32_t(now - since) < int32_t(hold_ms);
}

inline unsigned card_text_len(const char* s) {
    unsigned n = 0;
    while (s && s[n] && n < CardTextMax) ++n;
    while (n && s[n] && (uint8_t(s[n]) & 0xC0) == 0x80) --n;   // never cut a UTF-8 character in half (CJK: 3 bytes)
    return n;
}
// Writes the payload into out (capacity bytes); returns its length, 0 if it does not fit.
inline unsigned card_payload(uint8_t* out, unsigned capacity, unsigned style, unsigned position_ms, unsigned duration_ms,
                             const char* title, const char* artist, const char* album, uint32_t art_id,
                             const uint8_t* art, unsigned art_size) {
    const unsigned t = card_text_len(title), a = card_text_len(artist), l = card_text_len(album);
    const unsigned total = CardHeaderSize + t + a + l + art_size;
    if (total > capacity || total > MaxCardPayload) return 0;
    out[0] = 1; out[1] = uint8_t(style); out[2] = out[3] = 0;
    put32(out + 4, position_ms); put32(out + 8, duration_ms); put32(out + 12, art_id); put32(out + 16, art_size);
    card_put16(out + 20, t); card_put16(out + 22, a); card_put16(out + 24, l); card_put16(out + 26, 0);
    unsigned o = CardHeaderSize;
    memcpy(out + o, title, t); o += t;
    memcpy(out + o, artist, a); o += a;
    memcpy(out + o, album, l); o += l;
    if (art_size) memcpy(out + o, art, art_size);
    return total;
}
struct CardFields {
    unsigned style, position_ms, duration_ms, art_size;
    uint32_t art_id;
    const uint8_t* art;
    char title[CardTextMax + 1], artist[CardTextMax + 1], album[CardTextMax + 1];
};
inline bool parse_card(const uint8_t* p, unsigned size, CardFields& f) {
    if (size < CardHeaderSize || p[0] != 1) return false;
    f.style = p[1]; f.position_ms = be32(p + 4); f.duration_ms = be32(p + 8);
    f.art_id = be32(p + 12); f.art_size = be32(p + 16);
    const unsigned t = card_be16(p + 20), a = card_be16(p + 22), l = card_be16(p + 24);
    if (t > CardTextMax || a > CardTextMax || l > CardTextMax ||
        CardHeaderSize + t + a + l + (unsigned long long)f.art_size != size) return false;
    unsigned o = CardHeaderSize;
    memcpy(f.title, p + o, t); f.title[t] = 0; o += t;
    memcpy(f.artist, p + o, a); f.artist[a] = 0; o += a;
    memcpy(f.album, p + o, l); f.album[l] = 0; o += l;
    f.art = f.art_size ? p + o : 0;
    return true;
}
// Temps payload: u8 version (1), u8 flags (bit 0: show F), then oil, coolant, outside as signed big-endian tenths of
// a degree C, -32768 = no value (car/engine_temps.hpp kTempNone). Values beyond 16 bits are clamped, never wrapped.
struct TempsFields { bool fahrenheit; int16_t oil, coolant, outside; };
inline unsigned temps_put(uint8_t* b, int v) {
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32767;
    const uint16_t u = uint16_t(int16_t(v));
    return card_put16(b, u);
}
inline unsigned temps_payload(uint8_t* out, bool fahrenheit, int oil, int coolant, int outside) {
    out[0] = 1;
    out[1] = fahrenheit ? 1 : 0;
    temps_put(out + 2, oil);
    temps_put(out + 4, coolant);
    temps_put(out + 6, outside);
    return TempsPayloadSize;
}
inline bool parse_temps(const uint8_t* p, unsigned size, TempsFields& f) {
    if (size != TempsPayloadSize || p[0] != 1) return false;
    f.fahrenheit = (p[1] & 1) != 0;
    f.oil = int16_t(card_be16(p + 2));
    f.coolant = int16_t(card_be16(p + 4));
    f.outside = int16_t(card_be16(p + 6));
    return true;
}
inline bool annexb_idr(const uint8_t* bytes, size_t size) {
    // A three-byte start code also matches the tail of a four-byte start code.
    for (size_t i = 2; i + 1 < size; ++i) {
        if (bytes[i] == 1 && bytes[i - 1] == 0 && bytes[i - 2] == 0 && (bytes[i + 1] & 31) == 5) {
            return true;
        }
    }
    return false;
}

// Bounded protobuf varint reader for AA control fields (not media bytes).
inline unsigned field(const uint8_t* bytes, size_t size, unsigned wanted, unsigned fallback) {
    size_t cursor = 0;
    while (cursor < size) {
        uint64_t tag = 0;
        uint64_t value = 0;
        unsigned shift = 0;
        do {
            if (cursor == size || shift > 63) {
                return fallback;
            }
            const uint8_t byte = bytes[cursor++];
            tag |= uint64_t(byte & 127) << shift;
            shift += 7;
            if (!(byte & 128)) {
                break;
            }
        } while (true);

        const unsigned wire_type = unsigned(tag) & 7;
        if (wire_type == 0 || wire_type == 2) {
            shift = 0;
            do {
                if (cursor == size || shift > 63) {
                    return fallback;
                }
                const uint8_t byte = bytes[cursor++];
                value |= uint64_t(byte & 127) << shift;
                shift += 7;
                if (!(byte & 128)) {
                    break;
                }
            } while (true);
            if (wire_type == 0 && tag >> 3 == wanted) {
                return value > 0xffffffffu ? fallback : unsigned(value);
            }
            if (wire_type == 2) {
                if (value > size - cursor) {
                    return fallback;
                }
                cursor += size_t(value);
            }
        } else if (wire_type == 1 || wire_type == 5) {
            const size_t skip = wire_type == 1 ? 8 : 4;
            if (skip > size - cursor) {
                return fallback;
            }
            cursor += skip;
        } else {
            return fallback;
        }
    }
    return fallback;
}

} // namespace aa_cluster
