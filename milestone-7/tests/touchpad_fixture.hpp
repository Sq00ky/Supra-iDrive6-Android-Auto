// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Reads tests/fixtures/touchpad_i01.txt: the I01 pad's C44 / C45 frames, per session.
#ifndef TOUCHPAD_FIXTURE_HPP
#define TOUCHPAD_FIXTURE_HPP

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace touchpad_fixture {

struct Frame {
    uint32_t ms;
    uint16_t fkt;                 // 0xC44 samples, 0xC45 handwriting result (after a lift)
    std::vector<uint8_t> data;
};
typedef std::vector<Frame> Session;

inline std::vector<Session> load(const char* path = "tests/fixtures/touchpad_i01.txt") {
    std::vector<Session> out;
    FILE* f = fopen(path, "r");
    if (!f) { fprintf(stderr, "cannot open %s (run from milestone-7)\n", path); exit(1); }
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        if (strncmp(line, "session", 7) == 0) { out.push_back(Session()); continue; }
        if (out.empty()) continue;
        char* p = line;
        Frame fr;
        fr.ms = (uint32_t)strtoul(p, &p, 10);
        while (*p == ' ') ++p;
        fr.fkt = (uint16_t)strtoul(p, &p, 16);
        for (;;) {
            char* e;
            unsigned long b = strtoul(p, &e, 16);
            if (e == p) break;
            fr.data.push_back((uint8_t)b);
            p = e;
        }
        out.back().push_back(fr);
    }
    fclose(f);
    return out;
}

} // namespace touchpad_fixture

#endif
