// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_ENGINE_TEMPS_HPP
#define CAR_ENGINE_TEMPS_HPP

// The temperatures page on the cluster (iDrive: Settings > Cluster & HUD > Cluster panel > "Temperatures instead of
// map"): engine oil, coolant and outside temperature, read from the head unit's own MOST traffic and drawn by
// kombi-player (cluster/video/temps_card.hpp) in place of the map and the media card.
//
// Where the values come from, as the head unit's own firmware reads them (not guessed):
//   05/00 fkt CB8  Vehicle.EngineTemperature, Status, 2 bytes: byte 0 engine (coolant) raw, byte 1 engine oil raw,
//                  degrees C = raw - 48. HmiMain3D binds CPxyVehicle::CEngineTemperature to fkt 0xCB8 and parses two
//                  u8; libhmiremoting turns them into the BMW Apps value engine.temperature as
//                  {"temperature":{"engine":raw0-48,"oil":raw1-48}}.
//   71/00 fkt 256  Climate.TemperatureExterior, Status, 1 byte: degrees C = raw * 0.5 - 40, 0xFF = no value
//                  (libhmiremoting: sensors.temperatureExterior, the same formula and the same 0xFF check).
//   05/00 fkt CE8  Vehicle.OilTemperature, 1 byte: not used, its scale is not known. Oil comes from CB8.
// 0xFF in an engine byte is taken as "no value" too (the BMW signal convention; 207 C is not a real reading).
// The "O. temp." rows of the cluster's own test menu are this outside temperature (Aussentemperatur), not an
// oxygen sensor.
//
// Nothing here sends: the MOST reader is car/engine_temps_observer.hpp. Pure: tests/test_engine_temps.cpp.

#include "nbt_paths.hpp"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

namespace nbt {
namespace car {

const uint8_t kEngineTempFBlock = 0x05, kEngineTempInst = 0x00;
const uint16_t kEngineTempFkt = 0xCB8;
const uint8_t kClimateFBlock = 0x71, kClimateInst = 0x00;
const uint16_t kOutsideTempFkt = 0x256;

// Tenths of a degree C; kTempNone = no value (never sent, gone stale, or the car said 0xFF).
const int16_t kTempNone = -32768;
// A value not refreshed for this long is shown as "--" again (the reader asks every 2 s).
const uint32_t kTempStaleMs = 15000;

inline int16_t engineByteToTenths(uint8_t raw) { return raw == 0xFF ? kTempNone : (int16_t)(((int)raw - 48) * 10); }
inline int16_t outsideByteToTenths(uint8_t raw) { return raw == 0xFF ? kTempNone : (int16_t)((int)raw * 5 - 400); }

// fkt CB8: false for a payload too short to hold both bytes.
inline bool decodeEngineTemperature(const uint8_t* p, size_t n, int16_t& coolant, int16_t& oil) {
    if (!p || n < 2) return false;
    coolant = engineByteToTenths(p[0]);
    oil = engineByteToTenths(p[1]);
    return true;
}
// fkt 256 on 71/00.
inline bool decodeOutsideTemperature(const uint8_t* p, size_t n, int16_t& outside) {
    if (!p || n < 1) return false;
    outside = outsideByteToTenths(p[0]);
    return true;
}

// Whole degrees for the page, rounded half away from zero: tenths of C in, C or F out.
inline int displayDegrees(int tenthsC, bool fahrenheit) {
    long t = tenthsC;                                   // tenths of the unit shown
    if (fahrenheit) {
        const long x = t * 18;                          // hundredths of F above 32 F
        t = (x >= 0 ? (x + 5) / 10 : -((-x + 5) / 10)) + 320;
    }
    return (int)(t >= 0 ? (t + 5) / 10 : -((-t + 5) / 10));
}

struct EngineTemps {
    int16_t oil, coolant, outside;      // tenths of C, kTempNone = none
};

// The last value of each, with the time it came. Not thread-safe: the reader guards it.
class EngineTempsState {
public:
    EngineTempsState() { clear(); }
    void clear() {
        v_.oil = v_.coolant = v_.outside = kTempNone;
        oilMs_ = coolantMs_ = outsideMs_ = 0;
        haveOil_ = haveCoolant_ = haveOutside_ = false;
    }
    void setEngine(int16_t coolant, int16_t oil, uint32_t now) {
        v_.coolant = coolant; coolantMs_ = now; haveCoolant_ = true;
        v_.oil = oil; oilMs_ = now; haveOil_ = true;
    }
    void setOutside(int16_t outside, uint32_t now) { v_.outside = outside; outsideMs_ = now; haveOutside_ = true; }
    EngineTemps snapshot(uint32_t now) const {
        EngineTemps t;
        t.oil = fresh(haveOil_, oilMs_, now) ? v_.oil : kTempNone;
        t.coolant = fresh(haveCoolant_, coolantMs_, now) ? v_.coolant : kTempNone;
        t.outside = fresh(haveOutside_, outsideMs_, now) ? v_.outside : kTempNone;
        return t;
    }

private:
    static bool fresh(bool have, uint32_t at, uint32_t now) { return have && (uint32_t)(now - at) < kTempStaleMs; }
    EngineTemps v_;
    uint32_t oilMs_, coolantMs_, outsideMs_;
    bool haveOil_, haveCoolant_, haveOutside_;
};

// The setting: NBT_KOMBI_TEMPS in nbt-aad.env (0/off/no/false = off, anything else = on), else the flag file
// kombi-temps (the iDrive checkbox). Unit: NBT_KOMBI_TEMPS_UNIT=F|C, else the flag file kombi-temps-f. Celsius by
// default. Cheap enough to read every second.
const char* const kKombiTempsFlagName = "kombi-temps";
const char* const kKombiTempsFFlagName = "kombi-temps-f";
inline bool envOff(const char* e) {
    return !strcmp(e, "0") || !strcmp(e, "off") || !strcmp(e, "no") || !strcmp(e, "false");
}
inline bool kombiTempsSetting(bool* fahrenheit) {
    if (fahrenheit) {
        const char* u = getenv("NBT_KOMBI_TEMPS_UNIT");
        if (u && *u) *fahrenheit = (u[0] == 'F' || u[0] == 'f');
        else *fahrenheit = nbt::flagSet(kKombiTempsFFlagName);
    }
    const char* e = getenv("NBT_KOMBI_TEMPS");
    if (e && *e) return !envOff(e);
    return nbt::flagSet(kKombiTempsFlagName);
}

} // namespace car
} // namespace nbt

#endif
