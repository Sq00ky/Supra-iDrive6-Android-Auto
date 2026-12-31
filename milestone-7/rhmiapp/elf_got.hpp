// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// Key hook: finds the word through which a loaded library calls one of its own exported functions (its GOT entry), from
// the library's own ELF tables in memory. So the hook needs no address that changes with the firmware for this part.
// Pure and read-only, host-tested in tests/test_elf_got.cpp. Every table must lie inside the library's loaded segments;
// anything unexpected gives 0 (no hook).
#ifndef NBT_AAD_ELF_GOT_HPP
#define NBT_AAD_ELF_GOT_HPP

#include <stdint.h>
#include <string.h>

namespace nbt {
namespace elfgot {

class Image {
public:
    // img: where the library is loaded; base: the same address as the 32-bit number the loader may have added to the
    // table pointers (0 = pointers are plain offsets).
    Image(const uint8_t* img, uint32_t base) : img_(img), base_(base), ph_(0), phnum_(0) {
        static const uint8_t ident[6] = { 0x7f, 'E', 'L', 'F', 1, 1 };       // 32-bit, little endian
        if (!img || memcmp(img, ident, 6) || u16(16) != 3 || u16(18) != 40 || u16(42) != 32) return;   // ARM, shared
        const uint32_t ph = u32(28), n = u16(44);
        if (ph < 52 || n == 0 || n > 16 || ph + n * 32 > 4096) return;       // the first page is always loaded
        ph_ = ph;
        phnum_ = n;
    }

    // Offset of the writable GOT word for `sym` from the load address, or 0.
    uint32_t jumpSlot(const char* sym) const {
        uint32_t dyn = 0, dynLen = 0;
        for (uint32_t i = 0; i < phnum_; ++i)
            if (field(i, 0) == 2) { dyn = field(i, 2); dynLen = field(i, 5); }
        if (!dynLen || !loaded(dyn, dynLen, 0)) return 0;
        uint32_t str = 0, strLen = 0, syms = 0, rel = 0, relLen = 0, relType = 0;
        for (uint32_t o = 0; o + 8 <= dynLen; o += 8) {
            const uint32_t tag = u32(dyn + o), v = u32(dyn + o + 4);
            if (tag == 0) break;
            if (tag == 5) str = offset(v);
            else if (tag == 6) syms = offset(v);
            else if (tag == 10) strLen = v;
            else if (tag == 2) relLen = v;
            else if (tag == 20) relType = v;
            else if (tag == 23) rel = offset(v);
        }
        if (relType != 17 || !str || !syms || !loaded(rel, relLen, 0) || !loaded(str, strLen, 0)) return 0;
        const uint32_t want = (uint32_t)strlen(sym) + 1;
        uint32_t found = 0;
        for (uint32_t o = 0; o + 8 <= relLen; o += 8) {
            const uint32_t slot = u32(rel + o), info = u32(rel + o + 4), s = syms + 16u * (info >> 8);
            if ((info & 0xff) != 22 || !loaded(s, 16, 0)) continue;          // R_ARM_JUMP_SLOT
            const uint32_t name = u32(s);
            if (name > strLen || want > strLen - name || memcmp(img_ + str + name, sym, want)) continue;
            if (found || (slot & 3) || !loaded(slot, 4, 2) || sealed(slot)) return 0;
            found = slot;
        }
        return found;
    }

private:
    uint16_t u16(uint32_t o) const { uint16_t v; memcpy(&v, img_ + o, 2); return v; }
    uint32_t u32(uint32_t o) const { uint32_t v; memcpy(&v, img_ + o, 4); return v; }
    uint32_t field(uint32_t i, uint32_t f) const { return u32(ph_ + 32 * i + 4 * f); }
    uint32_t offset(uint32_t v) const { return base_ && v >= base_ ? v - base_ : v; }
    bool loaded(uint32_t o, uint32_t len, uint32_t flags) const {
        for (uint32_t i = 0; i < phnum_; ++i) {
            const uint32_t va = field(i, 2), size = field(i, 5);
            if (field(i, 0) == 1 && len && o >= va && len <= size && o - va <= size - len && (field(i, 6) & flags) == flags)
                return true;
        }
        return false;
    }
    bool sealed(uint32_t o) const {                                          // PT_GNU_RELRO: read-only after loading
        for (uint32_t i = 0; i < phnum_; ++i)
            if (field(i, 0) == 0x6474e552u && o >= field(i, 2) && o - field(i, 2) < field(i, 5)) return true;
        return false;
    }
    const uint8_t* img_;
    uint32_t base_, ph_, phnum_;
};

}  // namespace elfgot
}  // namespace nbt

#endif
