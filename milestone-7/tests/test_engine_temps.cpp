// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The temperatures page's values (car/engine_temps.hpp): the head unit's own MOST encodings, rounding in C and F,
// values going stale, the setting, and the loopback packet that carries them to kombi-player (cluster/video/protocol.hpp).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "car/engine_temps.hpp"
#include "cluster/video/protocol.hpp"

using namespace nbt::car;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    // 05/00 fkt CB8: coolant raw - 48, oil raw - 48 (libhmiremoting engine.temperature)
    int16_t coolant = 0, oil = 0;
    const uint8_t warm[2] = {0x88, 0x8C};
    CHECK(decodeEngineTemperature(warm, 2, coolant, oil) && coolant == 880 && oil == 920);
    const uint8_t cold[3] = {0x30, 0xFF, 0x00};           // 0 C, oil no value; a longer payload is fine
    CHECK(decodeEngineTemperature(cold, 3, coolant, oil) && coolant == 0 && oil == kTempNone);
    const uint8_t freezing[2] = {0x00, 0x1E};             // the lowest the encoding has: -48 C; -18 C
    CHECK(decodeEngineTemperature(freezing, 2, coolant, oil) && coolant == -480 && oil == -180);
    CHECK(!decodeEngineTemperature(warm, 1, coolant, oil));
    CHECK(!decodeEngineTemperature(NULL, 2, coolant, oil));
    // 71/00 fkt 256: raw * 0.5 - 40, 0xFF no value (libhmiremoting sensors.temperatureExterior)
    int16_t outside = 0;
    const uint8_t o1[1] = {0x7D}, o2[1] = {0x00}, o3[1] = {0xFF}, o4[1] = {0x75};
    CHECK(decodeOutsideTemperature(o1, 1, outside) && outside == 225);
    CHECK(decodeOutsideTemperature(o2, 1, outside) && outside == -400);
    CHECK(decodeOutsideTemperature(o3, 1, outside) && outside == kTempNone);
    CHECK(decodeOutsideTemperature(o4, 1, outside) && outside == 185);   // 18.5 C: the photo's ~67 F morning
    CHECK(!decodeOutsideTemperature(o1, 0, outside));

    // whole degrees, half away from zero
    CHECK(displayDegrees(225, false) == 23 && displayDegrees(-225, false) == -23 && displayDegrees(224, false) == 22);
    CHECK(displayDegrees(880, false) == 88 && displayDegrees(0, false) == 0 && displayDegrees(-4, false) == 0);
    CHECK(displayDegrees(880, true) == 190);      // 190.4 F
    CHECK(displayDegrees(1000, true) == 212 && displayDegrees(0, true) == 32 && displayDegrees(-400, true) == -40);
    CHECK(displayDegrees(225, true) == 73);       // 72.5 F
    CHECK(displayDegrees(370, true) == 99);       // 98.6 F
    CHECK(displayDegrees(-178, true) == 0);       // -0.04 F
    CHECK(displayDegrees(-200, true) == -4);      // -4 F
    CHECK(displayDegrees(185, true) == 65);       // 65.3 F

    // the last value of each, gone after kTempStaleMs
    EngineTempsState s;
    EngineTemps t = s.snapshot(1000);
    CHECK(t.oil == kTempNone && t.coolant == kTempNone && t.outside == kTempNone);
    s.setEngine(880, 920, 1000);
    t = s.snapshot(1000 + kTempStaleMs - 1);
    CHECK(t.coolant == 880 && t.oil == 920 && t.outside == kTempNone);
    t = s.snapshot(1000 + kTempStaleMs);
    CHECK(t.coolant == kTempNone && t.oil == kTempNone);
    s.setOutside(225, 0xFFFFF000u);                      // across the millisecond wrap
    CHECK(s.snapshot(0x00000100u).outside == 225);
    s.clear();
    CHECK(s.snapshot(0x00000100u).outside == kTempNone);

    // the setting: the env wins, Celsius by default
    bool f = true;
    unsetenv("NBT_KOMBI_TEMPS_UNIT");
    setenv("NBT_KOMBI_TEMPS", "1", 1);
    CHECK(kombiTempsSetting(&f) && !f);
    setenv("NBT_KOMBI_TEMPS_UNIT", "F", 1);
    CHECK(kombiTempsSetting(&f) && f);
    setenv("NBT_KOMBI_TEMPS_UNIT", "c", 1);
    CHECK(kombiTempsSetting(&f) && !f);
    setenv("NBT_KOMBI_TEMPS", "off", 1);
    CHECK(!kombiTempsSetting(&f));
    setenv("NBT_KOMBI_TEMPS", "0", 1);
    CHECK(!kombiTempsSetting(NULL));

    // the Temps packet
    using namespace aa_cluster;
    uint8_t p[TempsPayloadSize];
    CHECK(temps_payload(p, true, 920, -480, kTempNone) == TempsPayloadSize);
    TempsFields tf;
    CHECK(parse_temps(p, TempsPayloadSize, tf) && tf.fahrenheit && tf.oil == 920 && tf.coolant == -480 &&
          tf.outside == kTempNone);
    CHECK(temps_payload(p, false, 99999, -99999, 0) == TempsPayloadSize);   // clamped, never wrapped
    CHECK(parse_temps(p, TempsPayloadSize, tf) && !tf.fahrenheit && tf.oil == 32767 && tf.coolant == -32767 &&
          tf.outside == 0);
    CHECK(!parse_temps(p, TempsPayloadSize - 1, tf));
    p[0] = 2;
    CHECK(!parse_temps(p, TempsPayloadSize, tf));
    uint8_t h[HeaderSize];
    header(h, Temps, 7, TempsPayloadSize, 0);
    CHECK(valid_header(h));
    header(h, Temps, 7, TempsPayloadSize + 1, 0);
    CHECK(!valid_header(h));
    header(h, Temps + 1, 7, TempsPayloadSize, 0);
    CHECK(!valid_header(h));
    header(h, Card, 7, CardHeaderSize, 0);
    CHECK(valid_header(h));                              // the media card is unchanged

    if (fails) return 1;
    printf("[PASS] test_engine_temps\n");
    return 0;
}
