// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for rhmiapp/speller_input.hpp: decoding a speller press and editing the typed DPI.
#include "../rhmiapp/speller_input.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main() {
    // a whole-buffer string (u16 big-endian length, then the chars)
    { const unsigned char b[] = { 0, 1, '7' }; assert(nbt::spellerText(b, sizeof(b)) == "7"); }
    { const unsigned char b[] = { 0, 6, 'd', 'e', 'l', 'a', 'l', 'l' }; assert(nbt::spellerText(b, sizeof(b)) == "delall"); }
    // anything else: the longest printable run (a map with a key, a prefix byte...)
    { const unsigned char b[] = { 8, 0, 0, 0, 0, 0, 1, '5' }; assert(nbt::spellerText(b, sizeof(b)) == "5"); }
    { const unsigned char b[] = { 0, 9, 1, 2, 'd', 'e', 'l', 0 }; assert(nbt::spellerText(b, sizeof(b)) == "del"); }
    { const unsigned char b[] = { 0, 0, 1 }; assert(nbt::spellerText(b, sizeof(b)) == ""); }
    assert(nbt::spellerText(NULL, 0) == "");
    // the car (J29 log): [u16 action id][u16 length][UTF-16BE chars]
    { const unsigned char b[] = { 0x06, 0x73, 0, 1, 0, '1' }; assert(nbt::spellerText(b, sizeof(b)) == "1"); }
    { const unsigned char b[] = { 0x06, 0x73, 0, 1, 0, 'Y' }; assert(nbt::spellerText(b, sizeof(b)) == "Y"); }
    { const unsigned char b[] = { 0x06, 0x73, 0, 3, 0, 'd', 0, 'e', 0, 'l' }; assert(nbt::spellerText(b, sizeof(b)) == "del"); }
    { const unsigned char b[] = { 0x06, 0x73, 0, 6, 0, 'd', 0, 'e', 0, 'l', 0, 'a', 0, 'l', 0, 'l' };
      assert(nbt::spellerText(b, sizeof(b)) == "delall"); }
    { const unsigned char b[] = { 0x06, 0x74, 0, 3, 0, '1', 0, '4', 0, '0' }; assert(nbt::spellerText(b, sizeof(b)) == "140"); }
    { const unsigned char b[] = { 0x06, 0x74, 0, 2, 0, '1', 0, '4' }; assert(nbt::spellerText(b, sizeof(b)) == "14"); }
    { const unsigned char b[] = { 0x06, 0x74, 0, 0 }; assert(nbt::spellerText(b, sizeof(b)) == ""); }   // OK, empty field
    { const unsigned char b[] = { 0x06, 0x73, 0, 1, 0x00, 0xe4 }; assert(nbt::spellerText(b, sizeof(b)) == "?"); }   // a-umlaut
    { const unsigned char b[] = { 0, 2, 0, '4', 0, '2' }; assert(nbt::spellerText(b, sizeof(b)) == "42"); }   // without the id
    printf("decode OK\n");

    std::string v;
    assert(nbt::spellerApply(v, "1", 3) == nbt::SE_APPENDED && v == "1");
    assert(nbt::spellerApply(v, "5", 3) == nbt::SE_APPENDED && v == "15");
    assert(nbt::spellerApply(v, "A", 3) == nbt::SE_IGNORED && v == "15");           // letters on the speller: ignored
    assert(nbt::spellerApply(v, "2", 3) == nbt::SE_APPENDED && v == "152");
    assert(nbt::spellerApply(v, "0", 3) == nbt::SE_FULL && v == "152");             // three digits at most
    assert(nbt::spellerApply(v, "del", 3) == nbt::SE_DELETED && v == "15");
    assert(nbt::spellerApply(v, "DelSingle", 3) == nbt::SE_DELETED && v == "1");
    assert(nbt::spellerApply(v, "delall", 3) == nbt::SE_CLEARED && v.empty());
    assert(nbt::spellerApply(v, "del", 3) == nbt::SE_DELETED && v.empty());         // nothing left to delete
    assert(nbt::spellerApply(v, "", 3) == nbt::SE_IGNORED);
    assert(nbt::spellerApply(v, "14", 3) == nbt::SE_APPENDED && v == "14");        // a whole number at once
    printf("edit OK\n");

    // the car's key sequence from the log: 1, 4, 0 then OK carrying "140"
    {
        static const unsigned char k1[] = { 0x06, 0x73, 0, 1, 0, '1' }, k4[] = { 0x06, 0x73, 0, 1, 0, '4' },
                                   k0[] = { 0x06, 0x73, 0, 1, 0, '0' };
        std::string t;
        assert(nbt::spellerApply(t, nbt::spellerText(k1, sizeof(k1)), 3) == nbt::SE_APPENDED);
        assert(nbt::spellerApply(t, nbt::spellerText(k4, sizeof(k4)), 3) == nbt::SE_APPENDED);
        assert(nbt::spellerApply(t, nbt::spellerText(k0, sizeof(k0)), 3) == nbt::SE_APPENDED && t == "140");
    }
    // OK: its own text wins when it is a number, else the presses
    assert(nbt::spellerOkValue("140", "", 3) == "140");
    assert(nbt::spellerOkValue("140", "15", 3) == "140");
    assert(nbt::spellerOkValue("", "152", 3) == "152");
    assert(nbt::spellerOkValue("1Y4", "14", 3) == "14");      // letters in the field: the digits typed
    assert(nbt::spellerOkValue("1400", "", 3) == "");          // too long: nothing (the page asks for 80 - 320)
    printf("ok value OK\n");

    printf("[PASS] test_speller_input\n");
    return 0;
}
