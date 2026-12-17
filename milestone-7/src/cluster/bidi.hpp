// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// bidi: logical order -> visual order for text with right-to-left letters (Hebrew, Arabic, ...), header-only, no I/O.
//
// The J29 KOMBI draws a text model left to right exactly as it is sent, so a Hebrew street name or song title came out
// backwards. visualOrder() reorders one line by the Unicode Bidirectional Algorithm (UAX #9) before it is encoded:
// Hebrew / Arabic runs are reversed, numbers and Latin words inside them keep their order, brackets are mirrored and
// combining marks stay after their letter. Explicit embedding / isolate controls are dropped, not obeyed. Letters are
// not shaped: Arabic goes out in its base forms.
//
// Call it last, after any cut to the cluster's length: the cut must drop the logical end of the text.
// A text without a right-to-left letter comes back byte for byte. NBT_KOMBI_BIDI=0 turns the reordering off.
// fitLine() is that cut for a line the cluster would otherwise cut itself, on the wrong side of a right-to-left text.
#ifndef CLUSTER_BIDI_HPP
#define CLUSTER_BIDI_HPP

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace nbt {
namespace bidi {

// The bidirectional classes used here. Paragraph and segment separators count as white space (one line only).
enum Class { kL, kR, kAL, kEN, kES, kET, kAN, kCS, kNSM, kBN, kWS, kON };

struct Range {
    uint32_t first, last;
    Class cls;
};

// Everything not listed is kL. Sorted; the blocks a street name or a track title can hold.
inline Class classOf(uint32_t cp) {
    static const Range t[] = {
        {0x0000, 0x0008, kBN}, {0x0009, 0x000D, kWS}, {0x000E, 0x001B, kBN}, {0x001C, 0x0020, kWS},
        {0x0021, 0x0022, kON}, {0x0023, 0x0025, kET}, {0x0026, 0x002A, kON}, {0x002B, 0x002B, kES},
        {0x002C, 0x002C, kCS}, {0x002D, 0x002D, kES}, {0x002E, 0x002F, kCS}, {0x0030, 0x0039, kEN},
        {0x003A, 0x003A, kCS}, {0x003B, 0x0040, kON}, {0x005B, 0x0060, kON}, {0x007B, 0x007E, kON},
        {0x007F, 0x0084, kBN}, {0x0085, 0x0085, kWS}, {0x0086, 0x009F, kBN}, {0x00A0, 0x00A0, kCS},
        {0x00A1, 0x00A1, kON}, {0x00A2, 0x00A5, kET}, {0x00A6, 0x00A9, kON}, {0x00AB, 0x00AC, kON},
        {0x00AD, 0x00AD, kBN}, {0x00AE, 0x00AF, kON}, {0x00B0, 0x00B1, kET}, {0x00B2, 0x00B3, kEN},
        {0x00B4, 0x00B4, kON}, {0x00B6, 0x00B8, kON}, {0x00B9, 0x00B9, kEN}, {0x00BB, 0x00BF, kON},
        {0x00D7, 0x00D7, kON}, {0x00F7, 0x00F7, kON},
        {0x02B9, 0x02BA, kON}, {0x02C2, 0x02CF, kON}, {0x02D2, 0x02DF, kON}, {0x02E5, 0x02ED, kON},
        {0x02EF, 0x02FF, kON}, {0x0300, 0x036F, kNSM}, {0x0483, 0x0489, kNSM},
        // Hebrew
        {0x058A, 0x058A, kON}, {0x058D, 0x058E, kON}, {0x058F, 0x058F, kET}, {0x0590, 0x0590, kR},
        {0x0591, 0x05BD, kNSM}, {0x05BE, 0x05BE, kR}, {0x05BF, 0x05BF, kNSM}, {0x05C0, 0x05C0, kR},
        {0x05C1, 0x05C2, kNSM}, {0x05C3, 0x05C3, kR}, {0x05C4, 0x05C5, kNSM}, {0x05C6, 0x05C6, kR},
        {0x05C7, 0x05C7, kNSM}, {0x05C8, 0x05FF, kR},
        // Arabic
        {0x0600, 0x0605, kAN}, {0x0606, 0x0607, kON}, {0x0608, 0x0608, kAL}, {0x0609, 0x060A, kET},
        {0x060B, 0x060B, kAL}, {0x060C, 0x060C, kCS}, {0x060D, 0x060D, kAL}, {0x060E, 0x060F, kON},
        {0x0610, 0x061A, kNSM}, {0x061B, 0x064A, kAL}, {0x064B, 0x065F, kNSM}, {0x0660, 0x0669, kAN},
        {0x066A, 0x066A, kET}, {0x066B, 0x066C, kAN}, {0x066D, 0x066F, kAL}, {0x0670, 0x0670, kNSM},
        {0x0671, 0x06D5, kAL}, {0x06D6, 0x06DC, kNSM}, {0x06DD, 0x06DD, kAN}, {0x06DE, 0x06DE, kON},
        {0x06DF, 0x06E4, kNSM}, {0x06E5, 0x06E6, kAL}, {0x06E7, 0x06E8, kNSM}, {0x06E9, 0x06E9, kON},
        {0x06EA, 0x06ED, kNSM}, {0x06EE, 0x06EF, kAL}, {0x06F0, 0x06F9, kEN}, {0x06FA, 0x06FF, kAL},
        // Syriac, Arabic Supplement, Thaana, NKo, Samaritan, Mandaic, Arabic Extended
        {0x0700, 0x0710, kAL}, {0x0711, 0x0711, kNSM}, {0x0712, 0x072F, kAL}, {0x0730, 0x074A, kNSM},
        {0x074B, 0x07A5, kAL}, {0x07A6, 0x07B0, kNSM}, {0x07B1, 0x07BF, kAL}, {0x07C0, 0x07EA, kR},
        {0x07EB, 0x07F3, kNSM}, {0x07F4, 0x07F5, kR}, {0x07F6, 0x07F9, kON}, {0x07FA, 0x07FC, kR}, {0x07FD, 0x07FD, kNSM}, {0x07FE, 0x0815, kR},
        {0x0816, 0x0819, kNSM}, {0x081A, 0x081A, kR}, {0x081B, 0x0823, kNSM}, {0x0824, 0x0824, kR},
        {0x0825, 0x0827, kNSM}, {0x0828, 0x0828, kR}, {0x0829, 0x082D, kNSM}, {0x082E, 0x0858, kR},
        {0x0859, 0x085B, kNSM}, {0x085C, 0x085F, kR}, {0x0860, 0x088F, kAL}, {0x0890, 0x0891, kAN},
        {0x0892, 0x0896, kAL}, {0x0897, 0x089F, kNSM}, {0x08A0, 0x08C9, kAL}, {0x08CA, 0x08E1, kNSM},
        {0x08E2, 0x08E2, kAN}, {0x08E3, 0x08FF, kNSM},
        {0x1AB0, 0x1AFF, kNSM}, {0x1DC0, 0x1DFF, kNSM},
        // punctuation, currency, symbols
        {0x2000, 0x200A, kWS}, {0x200B, 0x200D, kBN}, {0x200F, 0x200F, kR}, {0x2010, 0x2027, kON},
        {0x2028, 0x2029, kWS}, {0x202A, 0x202E, kBN}, {0x202F, 0x202F, kCS}, {0x2030, 0x2034, kET},
        {0x2035, 0x2043, kON}, {0x2044, 0x2044, kCS}, {0x2045, 0x205E, kON}, {0x205F, 0x205F, kWS},
        {0x2060, 0x206F, kBN}, {0x2070, 0x2070, kEN}, {0x2074, 0x2079, kEN}, {0x207A, 0x207B, kES},
        {0x207C, 0x207E, kON}, {0x2080, 0x2089, kEN}, {0x208A, 0x208B, kES}, {0x208C, 0x208E, kON},
        {0x20A0, 0x20CF, kET}, {0x20D0, 0x20F0, kNSM}, {0x2116, 0x2118, kON}, {0x2122, 0x2122, kON},
        {0x2150, 0x215F, kON}, {0x2190, 0x2211, kON}, {0x2212, 0x2212, kES}, {0x2213, 0x2213, kET},
        {0x2214, 0x2335, kON}, {0x237B, 0x2394, kON}, {0x2396, 0x2429, kON}, {0x2460, 0x2487, kON},
        {0x2488, 0x249B, kEN}, {0x24EA, 0x26AB, kON}, {0x26AD, 0x27FF, kON}, {0x2900, 0x2BFF, kON},
        {0x2E00, 0x2E5D, kON}, {0x3000, 0x3000, kWS}, {0x3001, 0x3004, kON}, {0x3008, 0x3020, kON},
        {0x3030, 0x3030, kON},
        // presentation forms, variation selectors, fullwidth forms
        {0xFB1D, 0xFB1D, kR}, {0xFB1E, 0xFB1E, kNSM}, {0xFB1F, 0xFB28, kR}, {0xFB29, 0xFB29, kES},
        {0xFB2A, 0xFB4F, kR}, {0xFB50, 0xFD3D, kAL}, {0xFD3E, 0xFD4F, kON}, {0xFD50, 0xFDCE, kAL},
        {0xFDCF, 0xFDCF, kON}, {0xFDF0, 0xFDFC, kAL}, {0xFDFD, 0xFDFF, kON}, {0xFE00, 0xFE0F, kNSM},
        {0xFE10, 0xFE19, kON}, {0xFE20, 0xFE2F, kNSM}, {0xFE30, 0xFE4F, kON}, {0xFE70, 0xFEFE, kAL},
        {0xFEFF, 0xFEFF, kBN}, {0xFF01, 0xFF02, kON}, {0xFF03, 0xFF05, kET}, {0xFF06, 0xFF0A, kON},
        {0xFF0B, 0xFF0B, kES}, {0xFF0C, 0xFF0C, kCS}, {0xFF0D, 0xFF0D, kES}, {0xFF0E, 0xFF0F, kCS},
        {0xFF10, 0xFF19, kEN}, {0xFF1A, 0xFF1A, kCS}, {0xFF1B, 0xFF20, kON}, {0xFF3B, 0xFF40, kON},
        {0xFF5B, 0xFF65, kON}, {0xFFE0, 0xFFE1, kET}, {0xFFE2, 0xFFE4, kON}, {0xFFE5, 0xFFE6, kET},
        {0xFFF9, 0xFFFD, kON},
        // supplementary right-to-left blocks, emoji, tags
        {0x10800, 0x10FFF, kR}, {0x1E800, 0x1EFFF, kR}, {0x1F300, 0x1FAFF, kON}, {0xE0001, 0xE007F, kBN},
        {0xE0100, 0xE01EF, kNSM},
    };
    size_t lo = 0, hi = sizeof(t) / sizeof(t[0]);
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if (cp > t[mid].last) lo = mid + 1;
        else if (cp < t[mid].first) hi = mid;
        else return t[mid].cls;
    }
    return kL;
}

// A bracket pair: both the pairs rule N0 matches and the characters mirrored in right-to-left runs.
// The other side of a bracket (0 = cp is not one); *opening says which side cp is.
inline uint32_t otherBracket(uint32_t cp, bool* opening) {
    static const uint32_t p[][2] = {
        {'(', ')'}, {'[', ']'}, {'{', '}'}, {0x2045, 0x2046}, {0x3008, 0x3009}, {0x300A, 0x300B},
        {0x300C, 0x300D}, {0x300E, 0x300F}, {0x3010, 0x3011}, {0x3014, 0x3015}, {0x3016, 0x3017},
        {0x3018, 0x3019}, {0x301A, 0x301B}, {0xFF08, 0xFF09}, {0xFF3B, 0xFF3D}, {0xFF5B, 0xFF5D},
    };
    for (size_t i = 0; i < sizeof(p) / sizeof(p[0]); ++i) {
        if (cp == p[i][0]) { *opening = true; return p[i][1]; }
        if (cp == p[i][1]) { *opening = false; return p[i][0]; }
    }
    return 0;
}

inline uint32_t mirrored(uint32_t cp) {
    bool opening;
    const uint32_t b = otherBracket(cp, &opening);
    if (b) return b;
    switch (cp) {
        case '<': return '>';
        case '>': return '<';
        case 0x00AB: return 0x00BB;
        case 0x00BB: return 0x00AB;
        case 0x2039: return 0x203A;
        case 0x203A: return 0x2039;
        case 0x2264: return 0x2265;
        case 0x2265: return 0x2264;
        default: return cp;
    }
}

// UTF-8 -> code points, U+FFFD for invalid bytes (as kombinav::utf16be reads them).
inline std::vector<uint32_t> decode(const std::string& s) {
    std::vector<uint32_t> o;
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
            else for (size_t k = 1; k < n; ++k) {
                const uint8_t d = (uint8_t)s[i + k];
                if ((d & 0xC0) != 0x80) { cp = 0xFFFD; n = 1; break; }
                cp = (cp << 6) | (d & 0x3F);
            }
        }
        i += n;
        o.push_back(cp);
    }
    return o;
}

inline void append(std::string& s, uint32_t cp) {
    if (cp < 0x80) {
        s += (char)cp;
    } else if (cp < 0x800) {
        s += (char)(0xC0 | (cp >> 6));
        s += (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        s += (char)(0xE0 | (cp >> 12));
        s += (char)(0x80 | ((cp >> 6) & 0x3F));
        s += (char)(0x80 | (cp & 0x3F));
    } else {
        s += (char)(0xF0 | ((cp >> 18) & 0x07));
        s += (char)(0x80 | ((cp >> 12) & 0x3F));
        s += (char)(0x80 | ((cp >> 6) & 0x3F));
        s += (char)(0x80 | (cp & 0x3F));
    }
}

// The direction a resolved class counts as for the neutral rules: numbers count as right to left.
inline Class strongSide(Class c) {
    if (c == kL) return kL;
    if (c == kR || c == kEN || c == kAN) return kR;
    return kON;
}

// Rules W1-W7, N0-N2 on one line: t = the classes without the BNs, cps = the matching characters, embed = the
// paragraph direction (kL or kR). On return every entry is kL, kR, kEN or kAN.
inline void resolve(std::vector<Class>& t, const std::vector<uint32_t>& cps, Class embed) {
    const size_t n = t.size();
    const std::vector<Class> orig = t;
    Class prev = embed;                                   // W1: a mark takes the class before it
    for (size_t i = 0; i < n; ++i) {
        if (t[i] == kNSM) t[i] = prev;
        prev = t[i];
    }
    Class strong = embed;                                 // W2, W3: digits after Arabic letters are Arabic numbers
    for (size_t i = 0; i < n; ++i) {
        if (t[i] == kL || t[i] == kR || t[i] == kAL) strong = t[i];
        else if (t[i] == kEN && strong == kAL) t[i] = kAN;
    }
    for (size_t i = 0; i < n; ++i) if (t[i] == kAL) t[i] = kR;
    for (size_t i = 1; i + 1 < n; ++i) {                  // W4: one separator inside a number
        if (t[i] == kES && t[i - 1] == kEN && t[i + 1] == kEN) t[i] = kEN;
        else if (t[i] == kCS && t[i - 1] == t[i + 1] && (t[i - 1] == kEN || t[i - 1] == kAN)) t[i] = t[i - 1];
    }
    for (size_t i = 0; i < n;) {                          // W5: terminators next to a number
        if (t[i] != kET) { ++i; continue; }
        size_t j = i;
        while (j < n && t[j] == kET) ++j;
        if ((i > 0 && t[i - 1] == kEN) || (j < n && t[j] == kEN))
            for (size_t k = i; k < j; ++k) t[k] = kEN;
        i = j;
    }
    for (size_t i = 0; i < n; ++i) if (t[i] == kES || t[i] == kET || t[i] == kCS) t[i] = kON;   // W6
    strong = embed;                                       // W7: digits in a left-to-right stretch
    for (size_t i = 0; i < n; ++i) {
        if (t[i] == kL || t[i] == kR) strong = t[i];
        else if (t[i] == kEN && strong == kL) t[i] = kL;
    }

    // N0: both brackets of a pair take one direction, in the order of their opening brackets.
    std::vector<size_t> open, close(n, n);
    for (size_t i = 0; i < n; ++i) {
        bool opening = false;
        if (t[i] != kON || !otherBracket(cps[i], &opening)) continue;
        if (opening) {
            if (open.size() == 63) break;
            open.push_back(i);
        } else {
            for (size_t k = open.size(); k-- > 0;) {
                bool unused;
                if (otherBracket(cps[open[k]], &unused) != cps[i]) continue;
                close[open[k]] = i;
                open.resize(k);
                break;
            }
        }
    }
    const Class other = embed == kL ? kR : kL;
    for (size_t i = 0; i < n; ++i) {
        const size_t j = close[i];
        if (j == n) continue;
        bool same = false, opposite = false;
        for (size_t k = i + 1; k < j; ++k) {
            const Class s = strongSide(t[k]);
            if (s == embed) same = true;
            else if (s == other) opposite = true;
        }
        if (!same && !opposite) continue;
        Class dir = embed;
        if (!same) {                                      // only the other direction inside: look before the pair
            Class before = embed;
            for (size_t k = i; k-- > 0;) {
                const Class s = strongSide(t[k]);
                if (s != kON) { before = s; break; }
            }
            if (before == other) dir = other;
        }
        t[i] = dir;
        t[j] = dir;
        for (size_t k = i + 1; k < n && orig[k] == kNSM; ++k) t[k] = dir;
        for (size_t k = j + 1; k < n && orig[k] == kNSM; ++k) t[k] = dir;
    }

    for (size_t i = 0; i < n;) {                          // N1, N2: neutrals between two sides
        if (t[i] != kWS && t[i] != kON) { ++i; continue; }
        size_t j = i;
        while (j < n && (t[j] == kWS || t[j] == kON)) ++j;
        const Class a = i > 0 ? strongSide(t[i - 1]) : embed;
        const Class b = j < n ? strongSide(t[j]) : embed;
        for (size_t k = i; k < j; ++k) t[k] = a == b ? a : embed;
        i = j;
    }
}

// One line of UTF-8 in logical order -> the same line in the order its characters appear from left to right. The
// paragraph direction is that of the first letter with one. A text with no right-to-left character is returned as it is.
inline std::string reorder(const std::string& utf8) {
    const std::vector<uint32_t> all = decode(utf8);
    bool rtl = false;
    for (size_t i = 0; i < all.size() && !rtl; ++i) {
        const Class c = classOf(all[i]);
        rtl = c == kR || c == kAL || c == kAN;
    }
    if (!rtl) return utf8;

    std::vector<uint32_t> cps;                            // without the explicit embedding / isolate controls
    for (size_t i = 0; i < all.size(); ++i) {
        const uint32_t cp = all[i];
        if ((cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069)) continue;
        cps.push_back(cp);
    }
    const size_t n = cps.size();
    std::vector<Class> cls(n);
    int base = -1;                                        // P2, P3
    for (size_t i = 0; i < n; ++i) {
        cls[i] = cps[i] == 0x061C ? kAL : classOf(cps[i]);
        if (base < 0 && cls[i] == kL) base = 0;
        if (base < 0 && (cls[i] == kR || cls[i] == kAL)) base = 1;
    }
    if (base < 0) base = 0;

    std::vector<Class> t;
    std::vector<uint32_t> tc;
    for (size_t i = 0; i < n; ++i)
        if (cls[i] != kBN) { t.push_back(cls[i]); tc.push_back(cps[i]); }
    resolve(t, tc, base ? kR : kL);

    std::vector<int> level(n, base);
    for (size_t i = 0, k = 0; i < n; ++i) {               // I1, I2; a BN stays with the character before it
        if (cls[i] == kBN) { level[i] = i ? level[i - 1] : base; continue; }
        const Class c = t[k++];
        if (base & 1) level[i] = c == kR ? base : base + 1;
        else level[i] = c == kL ? base : c == kR ? base + 1 : base + 2;
    }
    for (size_t i = n; i-- > 0;) {                        // L1: trailing white space
        if (cls[i] != kWS && cls[i] != kBN) break;
        level[i] = base;
    }

    // L2, L3: reverse runs of letters, each with the combining marks that follow it.
    std::vector<size_t> start;
    for (size_t i = 0; i < n; ++i)
        if (i == 0 || cls[i] != kNSM) start.push_back(i);
    std::vector<size_t> order(start.size());
    int top = base;
    for (size_t u = 0; u < start.size(); ++u) {
        order[u] = u;
        if (level[start[u]] > top) top = level[start[u]];
    }
    for (int l = top; l > 0; --l) {
        for (size_t i = 0; i < order.size();) {
            if (level[start[order[i]]] < l) { ++i; continue; }
            size_t j = i;
            while (j < order.size() && level[start[order[j]]] >= l) ++j;
            for (size_t a = i, b = j - 1; a < b; ++a, --b) {
                const size_t tmp = order[a];
                order[a] = order[b];
                order[b] = tmp;
            }
            i = j;
        }
    }

    std::string out;
    for (size_t u = 0; u < order.size(); ++u) {
        const size_t from = start[order[u]];
        const size_t to = order[u] + 1 < start.size() ? start[order[u] + 1] : n;
        for (size_t i = from; i < to; ++i) {
            const uint32_t cp = cps[i];
            if (cp == 0x200E || cp == 0x200F || cp == 0x061C) continue;    // direction marks: nothing to draw
            append(out, (level[i] & 1) ? mirrored(cp) : cp);               // L4
        }
    }
    return out;
}

// False with NBT_KOMBI_BIDI=0 (a cluster that orders the text itself).
inline bool enabled() {
    const char* e = getenv("NBT_KOMBI_BIDI");
    return !(e && !strcmp(e, "0"));
}

// What a cluster text model is given: reorder(), unless NBT_KOMBI_BIDI=0.
inline std::string visualOrder(const std::string& utf8) {
    return enabled() ? reorder(utf8) : utf8;
}

// True when reorder() changes the text: it has a right-to-left letter or an Arabic-Indic digit.
inline bool hasRightToLeft(const std::string& utf8) {
    const std::vector<uint32_t> cps = decode(utf8);
    for (size_t i = 0; i < cps.size(); ++i) {
        const Class c = classOf(cps[i]);
        if (c == kR || c == kAL || c == kAN) return true;
    }
    return false;
}

// Whether a character takes room on the display: combining marks, direction marks and controls don't (reorder() drops
// the marks and the embedding / isolate controls).
inline bool takesRoom(uint32_t cp) {
    if (cp == 0x200E || cp == 0x200F || cp == 0x061C) return false;
    if ((cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069)) return false;
    const Class c = classOf(cp);
    return c != kNSM && c != kBN;
}

inline size_t drawnChars(const std::string& utf8) {
    const std::vector<uint32_t> cps = decode(utf8);
    size_t n = 0;
    for (size_t i = 0; i < cps.size(); ++i)
        if (takesRoom(cps[i])) ++n;
    return n;
}

// A right-to-left line longer than maxChars drawn characters, cut from its logical end to end in "...", maxChars in
// all. Call it before visualOrder(). The J29 cuts off what does not fit on the right of the line it draws, which is
// the end of a left-to-right line but the BEGINNING of a right-to-left one: a long Hebrew title showed its last words
// and lost its first. A text with no right-to-left character, one that fits, or maxChars 0 comes back as it is.
inline std::string fitLine(const std::string& utf8, size_t maxChars) {
    if (maxChars == 0 || !hasRightToLeft(utf8) || drawnChars(utf8) <= maxChars) return utf8;
    const size_t keep = maxChars > 3 ? maxChars - 3 : maxChars;
    const std::vector<uint32_t> cps = decode(utf8);
    std::vector<uint32_t> kept;
    size_t n = 0;
    for (size_t i = 0; i < cps.size(); ++i) {
        const bool counts = takesRoom(cps[i]);
        if (counts && n == keep) break;                   // the marks of the last letter kept stay with it
        kept.push_back(cps[i]);
        if (counts) ++n;
    }
    while (!kept.empty() && classOf(kept[kept.size() - 1]) == kWS) kept.pop_back();
    std::string out;
    for (size_t i = 0; i < kept.size(); ++i) append(out, kept[i]);
    if (maxChars > 3) out += "...";
    return out;
}

}  // namespace bidi
}  // namespace nbt

#endif
