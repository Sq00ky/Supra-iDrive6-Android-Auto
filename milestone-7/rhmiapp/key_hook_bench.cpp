// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// IDEmu bench for the key hook: LD_PRELOAD this into HmiMain3D and it runs key_hook_idrive.hpp (the same code as the
// iDrive app) from a thread of its own, once a second, with the inputs read from a control file instead of nbt-aad.
// Never installed on a car: `make rhmiapp/libKeyHookBench.so`, not part of `all`.
//
// Control file /var/opt/khbench.ctl, one line, re-read every second:
//   <modeField> <daemonAlive> <connected> <pretend> <ownMask> <flags> <publish>
//   e.g. "10 1 0 0 124 1 1" = block + bench, nbt-aad "running", no phone, the real firmware check, COM MEDIA NAV MAP OPTION are
//   Android Auto's, OPTION opens Settings, and the bench plays nbt-aad: it writes the ownership record itself (0 = stop,
//   the record goes stale)
// No file = nbt-aad not running. Log: /var/opt/khbench.log. Data dir (marker, keyhook-off): the hand install's /var/opt/aa.
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifndef RTLD_DEFAULT
#define RTLD_DEFAULT ((void*)-2)   // QNX value
#endif
#include "../src/nbt_paths.hpp"
#include "key_hook.hpp"
#include "dsi_hook.hpp"
#include "elf_got.hpp"
#include "../src/car/key_owner.hpp"

// Key hook: its own library is found by this symbol and kept loaded (key_hook_idrive.hpp pinLibrary).
extern "C" { __attribute__((visibility("default"))) int nbtKeyHookAnchor = 0; }

namespace {

const char* const kCtl = "/var/opt/khbench.ctl";
const char* const kLog = "/var/opt/khbench.log";

uint32_t nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000);
}

void alog(const char* fmt, ...) {
    char msg[384];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    char line[448];
    const uint32_t ms = nowMs();
    int n = snprintf(line, sizeof(line), "[%5u.%03u] [KeyHookBench] %s\n", ms / 1000u, ms % 1000u, msg);
    if (n < 0) return;
    if (n >= (int)sizeof(line)) n = (int)sizeof(line) - 1;
    int fd = open(kLog, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) return;
    ssize_t w = write(fd, line, (size_t)n);
    (void)w;
    close(fd);
}

bool fileExists(const char* p) { return access(p, F_OK) == 0; }

#define NBT_KEYHOOK_FILES "khbench"
#include "key_hook_idrive.hpp"

volatile int g_page = 0;                      // stands for "iDrive is on our blank page"
volatile uint32_t g_optionKeys = 0;
void onOptionKey() { ++g_optionKeys; }        // iDrive's MOST thread

void* benchLoop(void*) {
    keyhookimpl::g_onOptionKey = &onOptionKey;
    keyhookimpl::g_blankPage = &g_page;
    uint32_t optionLogged = 0;
    alog("bench library loaded into pid %d; control file %s", (int)getpid(), kCtl);
    for (;;) {
        sleep(1);
        keyhookimpl::TickIn t;
        memset(&t, 0, sizeof(t));
        FILE* f = fopen(kCtl, "r");
        if (f) {
            int mode = 0, alive = 0, conn = 0, pretend = 0, publish = 0, page = 0;
            unsigned mask = 0, flags = 0;
            if (fscanf(f, "%d %d %d %d %u %u %d %d", &mode, &alive, &conn, &pretend, &mask, &flags, &publish, &page) >= 7) {
                g_page = page;
                t.modeField = mode;
                t.daemonAlive = alive != 0;
                t.connected = conn != 0;
                keyhookimpl::g_pretendUntested = pretend != 0;   // as on a firmware it was never tested on
                if (publish) {
                    const nbt::keyown::Owner o = { mask, flags };
                    const nbt::keyown::Rec r = nbt::keyown::pack(o, nowMs());
                    const int fd = open(nbt::keyown::kPath, O_WRONLY | O_CREAT, 0666);
                    if (fd >= 0) { ssize_t w = pwrite(fd, &r, sizeof(r), 0); (void)w; close(fd); }
                }
            }
            fclose(f);
        }
        if (fileExists("/var/opt/khbench.stop")) {          // clean end of a bench run: the hook comes out
            keyhookimpl::shutdown();
            alog("bench stopped (khbench.stop)");
            return NULL;
        }
        keyhookimpl::tick(t);
        if (g_optionKeys != optionLogged) { optionLogged = g_optionKeys; alog("OPTION key for Settings: %u", optionLogged); }
    }
    return NULL;
}

__attribute__((constructor)) void benchInit() {
    pthread_t th;
    pthread_create(&th, NULL, benchLoop, NULL);
    pthread_detach(th);
}

}  // namespace
