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

    assert(nbt::spellerBar(80, 80, 320, 10, "#", ".") == "..........");
    assert(nbt::spellerBar(320, 80, 320, 10, "#", ".") == "##########");
    assert(nbt::spellerBar(140, 80, 320, 10, "#", ".") == "###.......");             // 2.5 cells, rounded
    assert(nbt::spellerBar(500, 80, 320, 4, "#", ".") == "####");
    printf("bar OK\n");
    printf("[PASS] test_speller_input\n");
    return 0;
}
