// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for rhmiapp/elf_got.hpp. With a file name and a symbol: loads that library's segments and prints the slot
// (for checking real firmware files, which are not in the repository).
#include "../rhmiapp/elf_got.hpp"
#include <assert.h>
#include <stdio.h>
#include <vector>

typedef std::vector<uint8_t> Mem;
static void p16(Mem& m, uint32_t o, uint16_t v) { memcpy(&m[o], &v, 2); }
static void p32(Mem& m, uint32_t o, uint32_t v) { memcpy(&m[o], &v, 4); }
static void ph(Mem& m, int i, uint32_t type, uint32_t va, uint32_t size, uint32_t flags) {
    const uint32_t o = 52 + 32 * i;
    p32(m, o, type); p32(m, o + 4, va); p32(m, o + 8, va); p32(m, o + 16, size); p32(m, o + 20, size); p32(m, o + 24, flags);
}

// One read-only segment (0..0xfff) with the tables, one writable (0x1000..0x1fff) with .dynamic and the GOT.
static Mem lib(uint32_t base) {
    Mem m(0x2000, 0);
    const uint8_t id[6] = { 0x7f, 'E', 'L', 'F', 1, 1 };
    memcpy(&m[0], id, 6);
    p16(m, 16, 3); p16(m, 18, 40); p32(m, 28, 52); p16(m, 42, 32); p16(m, 44, 4);
    ph(m, 0, 1, 0, 0x1000, 5); ph(m, 1, 1, 0x1000, 0x1000, 6); ph(m, 2, 2, 0x1000, 0x40, 6); ph(m, 3, 0x6474e551, 0, 0, 6);
    memcpy(&m[0x400], "\0Other\0Wanted\0WantedToo", 24);
    p32(m, 0x500 + 16, 1); p32(m, 0x500 + 32, 7); p32(m, 0x500 + 48, 14);          // symbols 1..3
    p32(m, 0x600, 0x1100); p32(m, 0x604, 1 << 8 | 22);
    p32(m, 0x608, 0x1108); p32(m, 0x60c, 3 << 8 | 22);
    p32(m, 0x610, 0x1104); p32(m, 0x614, 2 << 8 | 22);
    const uint32_t d[12] = { 5, base + 0x400, 6, base + 0x500, 10, 24, 2, 24, 20, 17, 23, base + 0x600 };
    memcpy(&m[0x1000], d, sizeof(d));
    return m;
}
static uint32_t slot(const Mem& m, uint32_t base) { return nbt::elfgot::Image(&m[0], base).jumpSlot("Wanted"); }

int main(int argc, char** argv) {
    if (argc == 3) {
        FILE* f = fopen(argv[1], "rb");
        if (!f) return 1;
        Mem file;
        for (int c; (c = fgetc(f)) != EOF;) file.push_back((uint8_t)c);
        fclose(f);
        uint32_t po; uint16_t n;
        memcpy(&po, &file[28], 4); memcpy(&n, &file[44], 2);
        Mem m(1 << 20, 0);
        for (int i = 0; i < n; ++i) {
            uint32_t h[8];
            memcpy(h, &file[po + 32 * i], 32);
            if (h[0] == 1 && h[2] + h[5] <= m.size()) memcpy(&m[h[2]], &file[h[1]], h[4]);
        }
        printf("%#x\n", nbt::elfgot::Image(&m[0], 0x78e8b000u).jumpSlot(argv[2]));
        return 0;
    }
    const uint32_t B = 0x78e8b000u;
    assert(slot(lib(0), B) == 0x1104);                         // table pointers left as offsets
    assert(slot(lib(B), B) == 0x1104);                         // ... or made absolute by the loader
    Mem m = lib(0);
    assert(nbt::elfgot::Image(&m[0], B).jumpSlot("Want") == 0 && nbt::elfgot::Image(&m[0], B).jumpSlot("Missing") == 0);
    assert(nbt::elfgot::Image(NULL, B).jumpSlot("Wanted") == 0);
    m = lib(0); m[1] = 'X';               assert(slot(m, B) == 0);
    m = lib(0); p16(m, 16, 2);            assert(slot(m, B) == 0);   // a program, not a library
    m = lib(0); p32(m, 0x610, 0x0100);    assert(slot(m, B) == 0);   // the slot is not writable
    m = lib(0); p32(m, 0x610, 0x9000);    assert(slot(m, B) == 0);   // ... or outside the library
    m = lib(0); p32(m, 0x600, 0x1100); p32(m, 0x604, 2 << 8 | 22); assert(slot(m, B) == 0);   // two slots: not clear which
    m = lib(0); p32(m, 0x614, 2 << 8 | 21); assert(slot(m, B) == 0); // another kind of entry
    m = lib(0); p32(m, 0x100c + 0, 0x7fffffff); assert(slot(m, B) == 0);   // symbol table outside the library
    m = lib(0); p32(m, 0x1014, 0xfffffff0u);    assert(slot(m, B) == 0);   // silly string table size
    m = lib(0); ph(m, 3, 0x6474e552, 0x1000, 0x1000, 4); assert(slot(m, B) == 0);   // sealed after loading
    printf("test_elf_got: all passed\n");
    return 0;
}
