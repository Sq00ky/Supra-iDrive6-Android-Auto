// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// stdout/stderr output of the daemon goes into the async log queue (async_log.hpp).
//
// Linked into nbt-aad only, with -Wl,--wrap=<fn> for each function below: every call in the daemon's own objects
// binds to __wrap_<fn>. While the async log is not running (subcommands, early start, after stop) each wrapper calls
// the real function. Output to any other FILE* goes straight to the real function. puts/putchar/fwrite/fputc are here
// because GCC turns printf("...\n") into puts, printf("x") into putchar and fprintf(f, "lit") into fwrite.
#include "async_log.hpp"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

using namespace nbt;

extern "C" {
int __real_printf(const char* fmt, ...);
int __real_vprintf(const char* fmt, va_list ap);
int __real_puts(const char* s);
int __real_putchar(int c);
int __real_fputs(const char* s, FILE* f);
int __real_fputc(int c, FILE* f);
size_t __real_fwrite(const void* p, size_t sz, size_t n, FILE* f);
int __real_fprintf(FILE* f, const char* fmt, ...);
int __real_vfprintf(FILE* f, const char* fmt, va_list ap);
void __real_perror(const char* s);
int __real_fflush(FILE* f);

static inline bool toLog(FILE* f) { return (f == stdout || f == stderr) && alog::active(); }

int __wrap_vprintf(const char* fmt, va_list ap) {
    if (!alog::active()) return __real_vprintf(fmt, ap);
    return alog::vprintf(fmt, ap);
}

int __wrap_printf(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = alog::active() ? alog::vprintf(fmt, ap) : __real_vprintf(fmt, ap);
    va_end(ap);
    return n;
}

int __wrap_vfprintf(FILE* f, const char* fmt, va_list ap) {
    if (!toLog(f)) return __real_vfprintf(f, fmt, ap);
    return alog::vprintf(fmt, ap);
}

int __wrap_fprintf(FILE* f, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = toLog(f) ? alog::vprintf(fmt, ap) : __real_vfprintf(f, fmt, ap);
    va_end(ap);
    return n;
}

int __wrap_puts(const char* s) {
    if (!alog::active()) return __real_puts(s);
    alog::write(s, strlen(s));
    alog::write("\n", 1);
    return 1;
}

int __wrap_putchar(int c) {
    if (!alog::active()) return __real_putchar(c);
    char ch = (char)c;
    alog::write(&ch, 1);
    return (unsigned char)c;
}

int __wrap_fputs(const char* s, FILE* f) {
    if (!toLog(f)) return __real_fputs(s, f);
    alog::write(s, strlen(s));
    return 1;
}

int __wrap_fputc(int c, FILE* f) {
    if (!toLog(f)) return __real_fputc(c, f);
    char ch = (char)c;
    alog::write(&ch, 1);
    return (unsigned char)c;
}

size_t __wrap_fwrite(const void* p, size_t sz, size_t n, FILE* f) {
    if (!toLog(f)) return __real_fwrite(p, sz, n, f);
    alog::write(static_cast<const char*>(p), sz * n);
    return n;
}

void __wrap_perror(const char* s) {
    if (!alog::active()) { __real_perror(s); return; }
    const char* e = strerror(errno);
    if (s && *s) { alog::write(s, strlen(s)); alog::write(": ", 2); }
    alog::write(e, strlen(e));
    alog::write("\n", 1);
}

// fflush(stdout/stderr) pushes the calling thread's unfinished line into the queue (a "waiting... " prompt before a
// long block is seen at once). Anything that reached the stdio buffer some other way (a putc macro, say) goes to
// fd 1, which is the RAM log, so the real flush is cheap and kept.
int __wrap_fflush(FILE* f) {
    if ((f == stdout || f == stderr || f == NULL) && alog::active()) alog::flush();
    return __real_fflush(f);
}
} // extern "C"
