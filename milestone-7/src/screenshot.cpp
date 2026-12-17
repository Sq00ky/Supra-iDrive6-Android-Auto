// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// nbt-aad --screenshot: reads the composed display 0 once and writes it to stdout as a PNG.
//
// Screen property ids and usage bits come from include/screen_video.h - the single set the rest of the tree uses. Two
// of them are worth knowing about, and both are documented where they are defined:
//   - SCREEN_PROPERTY_STRIDE is 44 on the unit's 6.5.0 SP1 libscreen (car-verified: it returns exactly width*4), not
//     the 58 that header used to carry; the header was corrected rather than copied here.
//   - SCREEN_USAGE_HW_NATIVE (bit 3) is the native-format bit this pixmap asks for. The daemon's window overlays set
//     bit 0|bit 2, which is a different (equally valid) pair; both are left at their car-proven values.
//
// The 10 s SIGALRM guard is armed before the first libscreen call and disarmed as soon as the pixels are in a malloc'd
// buffer, so a hang in context/pixmap/read is killed too, while the stdout transfer may take as long as SSH needs.

#include "screenshot.hpp"
#include "screenshot_png.hpp"
#include "nbt_paths.hpp"
#include "screen_video.h"

#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef NBT_SCREENSHOT_TIMEOUT_S
#define NBT_SCREENSHOT_TIMEOUT_S 10
#endif

namespace {

enum {
    kExitOk = 0,
    kExitUsage = 2,
    kExitTerminal = 3,
    kExitContext = 10,
    kExitDisplays = 11,
    kExitSize = 12,
    kExitPixmap = 13,
    kExitBuffer = 14,
    kExitRead = 15,
    kExitLayout = 16,
    kExitWrite = 17,
    kExitMemory = 18,
    kExitTimeout = 19
};

const char* volatile g_step = "";

// Async-signal-safe (write only). False with errno set.
bool writeAll(int fd, const void* data, size_t n) {
    const char* p = (const char*)data;
    while (n > 0) {
        ssize_t w = write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        p += w;
        n -= (size_t)w;
    }
    return true;
}

void onAlarm(int) {
    static const char kHead[] = "screenshot FAIL timeout in ";
    writeAll(2, kHead, sizeof kHead - 1);
    writeAll(2, g_step, strlen(g_step));
    writeAll(2, "\n", 1);
    _exit(kExitTimeout);
}

long monoMs() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

struct Shot {
    int w, h, stride, fmt;
    long readMs, copyMs;
    uint8_t* raw;  // PNG rows, see nbt::png::packRows
    const char* step;
    char why[160];
};

struct Screen {
    screen_context_t ctx;
    screen_display_t* disps;
    screen_pixmap_t pix;
};

int fail(Shot& s, int code, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
int fail(Shot& s, int code, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s.why, sizeof s.why, fmt, ap);
    va_end(ap);
    return code;
}

int failErrno(Shot& s, int code, int err) { return fail(s, code, "errno %d (%s)", err, strerror(err)); }

int grab(Shot& s, Screen& scr) {
    g_step = "context";
    if (screen_create_context(&scr.ctx, SCREEN_DISPLAY_MANAGER_CONTEXT) != 0) {
        scr.ctx = NULL;
        return failErrno(s, kExitContext, errno);
    }

    g_step = "displays";
    int count = 0;
    if (screen_get_context_property_iv(scr.ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &count) != 0) return failErrno(s, kExitDisplays, errno);
    if (count < 1) return fail(s, kExitDisplays, "count %d", count);
    scr.disps = (screen_display_t*)calloc((size_t)count, sizeof(screen_display_t));
    if (!scr.disps) return failErrno(s, kExitDisplays, ENOMEM);
    if (screen_get_context_property_pv(scr.ctx, SCREEN_PROPERTY_DISPLAYS, (void**)scr.disps) != 0)
        return failErrno(s, kExitDisplays, errno);
    screen_display_t disp = scr.disps[0];

    g_step = "size";
    int size[2] = {0, 0};
    if (screen_get_display_property_iv(disp, SCREEN_PROPERTY_SIZE, size) != 0) return failErrno(s, kExitSize, errno);
    if (!nbt::png::sizeOk(size[0], size[1])) return fail(s, kExitSize, "%dx%d", size[0], size[1]);
    s.w = size[0];
    s.h = size[1];

    g_step = "pixmap";
    if (screen_create_pixmap(&scr.pix, scr.ctx) != 0) {
        scr.pix = NULL;
        return failErrno(s, kExitPixmap, errno);
    }
    const int format = SCREEN_FORMAT_RGBA8888;
    const int usage = SCREEN_USAGE_READ | SCREEN_USAGE_HW_NATIVE;
    if (screen_set_pixmap_property_iv(scr.pix, SCREEN_PROPERTY_FORMAT, &format) != 0 ||
        screen_set_pixmap_property_iv(scr.pix, SCREEN_PROPERTY_USAGE, &usage) != 0 ||
        screen_set_pixmap_property_iv(scr.pix, SCREEN_PROPERTY_BUFFER_PIXELS, size) != 0)
        return failErrno(s, kExitPixmap, errno);

    g_step = "buffer";
    screen_buffer_t buf = NULL;
    if (screen_create_pixmap_buffer(scr.pix) != 0) return failErrno(s, kExitBuffer, errno);
    if (screen_get_pixmap_property_pv(scr.pix, SCREEN_PROPERTY_RENDER_BUFFERS, (void**)&buf) != 0)
        return failErrno(s, kExitBuffer, errno);

    g_step = "read";
    long t0 = monoMs();
    if (screen_read_display(disp, buf, 0, NULL, 0) != 0) return failErrno(s, kExitRead, errno);
    long t1 = monoMs();
    s.readMs = t1 - t0;

    g_step = "layout";
    void* ptr = NULL;
    int bufSize[2] = {0, 0};
    if (screen_get_buffer_property_pv(buf, SCREEN_PROPERTY_POINTER, &ptr) != 0 ||
        screen_get_buffer_property_iv(buf, SCREEN_PROPERTY_STRIDE, &s.stride) != 0 ||
        screen_get_buffer_property_iv(buf, SCREEN_PROPERTY_FORMAT, &s.fmt) != 0 ||
        screen_get_buffer_property_iv(buf, SCREEN_PROPERTY_BUFFER_PIXELS, bufSize) != 0)
        return failErrno(s, kExitLayout, errno);
    if (!ptr) return fail(s, kExitLayout, "pointer NULL");
    if (bufSize[0] != s.w || bufSize[1] != s.h)
        return fail(s, kExitLayout, "buffer %dx%d != display %dx%d", bufSize[0], bufSize[1], s.w, s.h);
    if (s.fmt != SCREEN_FORMAT_RGBA8888 && s.fmt != SCREEN_FORMAT_RGBX8888) return fail(s, kExitLayout, "format %d", s.fmt);
    if (s.stride < s.w * 4) return fail(s, kExitLayout, "stride %d < %d", s.stride, s.w * 4);

    g_step = "memory";
    s.raw = (uint8_t*)malloc(nbt::png::rawSize(s.w, s.h));
    if (!s.raw) return failErrno(s, kExitMemory, ENOMEM);
    nbt::png::packRows((const uint8_t*)ptr, s.w, s.h, s.stride, s.raw);
    s.copyMs = monoMs() - t1;
    return kExitOk;
}

// Reads display 0 into s.raw; libscreen is released before it returns, so the transfer never holds it.
int capture(Shot& s) {
    Screen scr;
    memset(&scr, 0, sizeof scr);
    int code = grab(s, scr);
    s.step = g_step;
    g_step = "cleanup";
    if (scr.pix) screen_destroy_pixmap(scr.pix);
    if (scr.ctx) screen_destroy_context(scr.ctx);
    free(scr.disps);
    return code;
}

// ctx: int that receives errno on failure.
bool putStdout(void* ctx, const uint8_t* p, size_t n) {
    if (writeAll(1, p, n)) return true;
    *(int*)ctx = errno;
    return false;
}

}  // namespace

int nbt::runScreenshotCommand(int argc, char**) {
    if (argc != 2) {
        fprintf(stderr, "screenshot FAIL usage (nbt-aad --screenshot takes no arguments)\n");
        return kExitUsage;
    }
    if (isatty(1)) {
        fprintf(stderr, "screenshot FAIL terminal (stdout is a terminal; run it from the laptop: "
                        "ssh ... \"%s/" NBT_DAEMON_NAME " --screenshot\" > shot.png)\n", appDir());
        return kExitTerminal;
    }
    signal(SIGPIPE, SIG_IGN);  // a vanished receiver becomes "FAIL write", not a silent death
    signal(SIGALRM, onAlarm);
    alarm(NBT_SCREENSHOT_TIMEOUT_S);  // armed before the first libscreen call: a hung context/pixmap/read is killed too

    Shot s;
    memset(&s, 0, sizeof s);
    int code = capture(s);
    alarm(0);  // pixels are in our own memory now: the transfer may take as long as SSH needs

    if (code == kExitOk) {
        s.step = "write";
        int err = EIO;
        if (!png::write(putStdout, &err, s.raw, s.w, s.h)) code = failErrno(s, kExitWrite, err);
    }
    free(s.raw);

    if (code == kExitOk)
        fprintf(stderr, "screenshot ok %dx%d stride %d fmt %d read %ld ms, copy %ld ms, %u bytes\n", s.w, s.h, s.stride,
                s.fmt, s.readMs, s.copyMs, (unsigned)png::fileSize(s.w, s.h));
    else
        fprintf(stderr, "screenshot FAIL %s %s\n", s.step, s.why);
    return code;
}
