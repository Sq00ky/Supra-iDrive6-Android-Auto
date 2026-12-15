// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the [Settings] lines at the top of the nbt-aad log (settings_report.hpp).
#include "settings_report.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace nbt::report;

static std::string entry(const char* name, const char* content) {
    return fileEntry(name, content, strlen(content), strlen(content));
}

int main() {
    // Passwords never reach the log; the VIN only as start...end.
    assert(envValue("NBT_WFD_PASS", "hunter22secret") == "(set, 14 characters, not shown)");
    assert(envValue("NBT_WFD_OWN_PASS", "") == "(empty)");
    assert(envValue("NBT_SOME_PSK", "x") == "(set, 1 characters, not shown)");
    assert(envValue("NBT_VIN", "WBA8E9G50GNT12345") == "WBA...2345");
    assert(envValue("NBT_VIN", "short") == "short");
    assert(envValue("NBT_DRIVING_STATUS", "parked-12345") == "parked-12345");   // not a VIN
    assert(envValue("NBT_SCREEN", "1440x540") == "1440x540");
    assert(envValue("NBT_KEY_COM", "65537") == "65537");            // a key mapping, not a secret
    assert(envValue("NBT_WFD_SSID", "DIRECT-ab") == "DIRECT-ab");
    assert(envValue("NBT_X", NULL) == "");

    // Settings files.
    assert(entry("autostart", "") == "autostart");                  // empty = ticked box
    assert(entry("vehicle", "bmw\n") == "vehicle=bmw");
    assert(entry("vid-dpi", "150\r\n") == "vid-dpi=150");
    assert(entry("keys", "COM=65537\nMAP=5\n") == "keys=COM=65537;MAP=5");
    assert(entry("cluster", "\n") == "cluster");
    const char bin[4] = { 'a', 0, 1, 'b' };
    assert(fileEntry("blob", bin, 4, 4) == "blob (4 bytes)");
    std::string big(100, 'x');
    assert(fileEntry("spp-model", big.c_str(), 64, 100) == "spp-model (100 bytes)");
    assert(entry("wfd-pass", "abc") == "wfd-pass (3 bytes)");       // secret-looking names: size only
    assert(entry("a4a-cert.pem", "abc") == "a4a-cert.pem (3 bytes)");
    assert(skipFile("vehicle.next") && skipFile("keys.next") && skipFile(".hidden") && skipFile("x.bak") &&
           skipFile("x~") && skipFile(""));
    assert(!skipFile("vehicle") && !skipFile("favourite-bar.disabled") && !skipFile("vid-dpi-default"));
    printf("[PASS] test_settings_report\n");
    return 0;
}
