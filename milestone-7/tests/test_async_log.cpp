// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for src/async_log.cpp: RAM log with two-file rotation, the copier (NBT_LOG_FILE and a fake USB stick),
// whole lines from many threads, the final copy when the USB setting reads off, and stop().
#include "async_log.hpp"
#include <assert.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

using namespace nbt;

static const char* const kDir = "/tmp/nbt_alog_test";
static const char* const kRam = "/tmp/nbt_alog_test/ram.log";
static const char* const kOld = "/tmp/nbt_alog_test/ram.old.log";
static const char* const kMnt = "/tmp/nbt_alog_test/mnt";
static const char* const kStick = "/tmp/nbt_alog_test/mnt/umass_a";
static const char* const kUsbLog = "/tmp/nbt_alog_test/mnt/umass_a/nbt-aad.log";
static const char* const kForced = "/tmp/nbt_alog_test/forced.log";

static std::string slurp(const char* path) {
    std::string s;
    FILE* f = fopen(path, "rb");
    if (!f) return s;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}

static long fileSize(const char* path) {
    struct stat st;
    return stat(path, &st) == 0 ? (long)st.st_size : -1;
}

static void clean() {
    int rc = system("rm -rf /tmp/nbt_alog_test && mkdir -p /tmp/nbt_alog_test/mnt");
    assert(rc == 0);
}

static alog::Config baseConfig() {
    alog::Config c;
    c.ram_path = kRam;
    c.ram_max = 32000;
    c.usb_root = kMnt;
    c.ring_bytes = 64 * 1024;
    c.writer_ms = 5;
    c.copy_ms = 40;
    c.copy_bytes = 4096;
    c.fsync_ms = 40;
    c.stick_check_ms = 20;
    return c;
}

static int count(const std::string& hay, const std::string& needle) {
    int n = 0;
    for (size_t p = hay.find(needle); p != std::string::npos; p = hay.find(needle, p + 1)) ++n;
    return n;
}

// Each thread writes kLines lines in three fragments; another thread's fragments must never land inside one.
static const int kThreads = 4, kLines = 600;

static void* writerThread(void* arg) {
    const int t = (int)(long)arg;
    for (int i = 0; i < kLines; ++i) {
        char a[32], b[32];
        snprintf(a, sizeof(a), "<T%d L%04d ", t, i);
        snprintf(b, sizeof(b), "payload-%d-%04d", t, i);
        alog::write(a, strlen(a));
        alog::write(b, strlen(b));
        alog::write(">\n", 2);
        if ((i % 20) == 0) usleep(1000);
    }
    return NULL;
}

// Every expected line exactly once and whole, in each thread's order.
static void checkLines(const std::string& log) {
    for (int t = 0; t < kThreads; ++t) {
        size_t last = 0;
        for (int i = 0; i < kLines; ++i) {
            char want[64];
            snprintf(want, sizeof(want), "<T%d L%04d payload-%d-%04d>\n", t, i, t, i);
            size_t p = log.find(want);
            if (p == std::string::npos || count(log, want) != 1) {
                fprintf(stderr, "missing / repeated: %s", want);
                assert(false);
            }
            assert(p >= last);
            last = p;
        }
    }
}

// NBT_LOG_FILE target, many threads, RAM rotation: all lines on the target, RAM bounded to two files.
static void testForcedFileRotation() {
    clean();
    alog::Config c = baseConfig();
    c.forced_path = kForced;
    assert(alog::start(c));
    assert(alog::active());
    usleep(30 * 1000);   // the copier opens the target first thing
    pthread_t th[kThreads];
    for (int t = 0; t < kThreads; ++t) pthread_create(&th[t], NULL, &writerThread, (void*)(long)t);
    for (int t = 0; t < kThreads; ++t) pthread_join(th[t], NULL);
    alog::stop(3000);
    assert(!alog::active());
    const alog::Stats st = alog::stats();
    assert(st.lines_dropped == 0);
    assert(st.usb_skipped == 0);
    assert(st.ram_rotations > 0);
    assert(st.usb_fsyncs > 0);
    assert(fileSize(kRam) <= c.ram_max && fileSize(kOld) <= c.ram_max && fileSize(kOld) > 0);
    const std::string out = slurp(kForced);
    assert(out.find("---- nbt-aad log appended to") == 0);
    checkLines(out);
    // The RAM files hold the tail: the last line of every thread is there.
    const std::string ram = slurp(kOld) + slurp(kRam);
    assert(ram.find("<T0 L0599 payload-0-0599>\n") != std::string::npos);
}

static volatile int g_usbOn = 0;
static bool usbOn() { return __sync_fetch_and_add(&g_usbOn, 0); }

// No stick at first; a stick appears (copied from the start of the RAM log); then the setting reads off while the
// stick is still there (the head unit shutting down): everything is copied before the USB log closes.
static void testLateStickAndFinalCopy() {
    clean();
    alog::Config c = baseConfig();
    c.ram_max = 1024 * 1024;   // no rotation here
    c.usb_enabled = &usbOn;
    __sync_lock_test_and_set(&g_usbOn, 1);
    assert(alog::start(c));
    for (int i = 0; i < 200; ++i) {
        char l[64];
        int n = snprintf(l, sizeof(l), "before stick %03d\n", i);
        alog::write(l, (size_t)n);
    }
    usleep(100 * 1000);
    assert(fileSize(kUsbLog) < 0);   // no stick yet
    int rc = system("mkdir -p /tmp/nbt_alog_test/mnt/umass_a");
    assert(rc == 0);
    usleep(200 * 1000);
    std::string usb = slurp(kUsbLog);
    assert(usb.find("before stick 000\n") != std::string::npos && usb.find("before stick 199\n") != std::string::npos);
    // Lines written now, then the setting goes off before the next 40 ms copy: the final copy must take them.
    for (int i = 0; i < 50; ++i) {
        char l[64];
        int n = snprintf(l, sizeof(l), "last words %02d\n", i);
        alog::write(l, (size_t)n);
    }
    usleep(15 * 1000);   // in the RAM log (writer every 5 ms)
    __sync_lock_test_and_set(&g_usbOn, 0);
    usleep(200 * 1000);
    usb = slurp(kUsbLog);
    assert(usb.find("last words 49\n") != std::string::npos);
    const long closedAt = fileSize(kUsbLog);
    alog::write("after close\n", 12);
    usleep(150 * 1000);
    assert(fileSize(kUsbLog) == closedAt);   // closed: nothing more goes there
    alog::stop(2000);
    const std::string ram = slurp(kRam);
    assert(ram.find("copying the lines logged so far, then the USB log closes") != std::string::npos);
    assert(ram.find("after close\n") != std::string::npos);
}

// urgentFlush copies at once, without waiting for the interval.
static void testUrgentFlush() {
    clean();
    alog::Config c = baseConfig();
    c.forced_path = kForced;
    c.copy_ms = 5000;
    c.fsync_ms = 5000;
    c.copy_bytes = 1 << 20;
    assert(alog::start(c));
    usleep(100 * 1000);   // target opened by the first check
    alog::write("[Main] Shutdown requested\n", 26);
    usleep(30 * 1000);    // to the RAM log
    alog::urgentFlush();
    usleep(100 * 1000);
    assert(slurp(kForced).find("[Main] Shutdown requested\n") != std::string::npos);
    alog::write("unfinished line", 15);   // no newline: stop() still writes it
    alog::stop(2000);
    assert(slurp(kForced).find("unfinished line") != std::string::npos);
}

// Restarts append to the same RAM log, nothing rotates; the copy target gets each run's own lines once.
static void testRestartsAppend() {
    clean();
    FILE* f = fopen(kRam, "w");
    assert(f);
    fputs("run 0\nkilled mid-li", f);
    fclose(f);
    alog::Config c = baseConfig();
    c.forced_path = kForced;
    for (int i = 1; i <= 4; ++i) {
        assert(alog::start(c));
        usleep(30 * 1000);
        char l[32];
        int n = snprintf(l, sizeof(l), "run %d\n", i);
        alog::write(l, (size_t)n);
        alog::stop(2000);
        assert(alog::stats().ram_rotations == 0);
    }
    const std::string ram = slurp(kRam), out = slurp(kForced);
    assert(ram.find("run 0\nkilled mid-li\n") == 0);
    assert(fileSize(kOld) < 0);
    assert(count(out, "run 0\n") == 0 && count(out, "killed") == 0);
    for (int i = 1; i <= 4; ++i) {
        char l[32];
        snprintf(l, sizeof(l), "run %d\n", i);
        assert(count(ram, l) == 1 && count(out, l) == 1);
    }
}

// The size limit counts what earlier runs left: a nearly full log rotates when this run's lines no longer fit.
static void testEarlierRunsCountTowardsLimit() {
    clean();
    alog::Config c = baseConfig();
    c.forced_path = kForced;
    const std::string before = std::string((size_t)c.ram_max - 21, 'x') + "\n";   // room for 20 bytes
    FILE* f = fopen(kRam, "w");
    assert(f);
    fputs(before.c_str(), f);
    fclose(f);
    assert(alog::start(c));
    usleep(30 * 1000);
    alog::write("this run, line one\n", 19);
    alog::write("this run, line two\n", 19);
    alog::stop(2000);
    assert(alog::stats().ram_rotations == 1);
    assert(slurp(kOld).find(before) == 0 && fileSize(kOld) <= c.ram_max);
    assert(fileSize(kRam) > 0 && fileSize(kRam) <= c.ram_max);
    const std::string both = slurp(kOld) + slurp(kRam), out = slurp(kForced);
    assert(count(both, "this run, line one\n") == 1 && count(both, "this run, line two\n") == 1);
    assert(count(out, "this run, line one\n") == 1 && count(out, "this run, line two\n") == 1);
    assert(count(out, "xxxx") == 0);
}

// NBT_RAM_LOG=0: nothing reaches the RAM file without a copy target; with one, lines from then on reach it.
static void testRamDisabled() {
    clean();
    alog::Config c = baseConfig();
    c.ram_enabled = false;
    c.usb_enabled = &usbOn;
    __sync_lock_test_and_set(&g_usbOn, 1);
    assert(alog::start(c));
    alog::write("not kept\n", 9);
    usleep(80 * 1000);
    assert(fileSize(kRam) == 0);
    int rc = system("mkdir -p /tmp/nbt_alog_test/mnt/umass_a");
    assert(rc == 0);
    usleep(100 * 1000);   // copy target open
    alog::write("kept\n", 5);
    usleep(150 * 1000);
    const std::string usb = slurp(kUsbLog);
    assert(usb.find("kept\n") != std::string::npos && usb.find("not kept") == std::string::npos);
    alog::stop(2000);
    assert(alog::stats().ram_discarded >= 9);   // "not kept" is counted as thrown away, not as logged
}

// Another process rotated the shared RAM log (a second nbt-aad): this one moves to the new file, does not rename
// again (which would push the other's file out), and does not count it as its own rotation.
static void testOtherProcessRotated() {
    clean();
    alog::Config c = baseConfig();
    assert(alog::start(c));
    alog::write("before\n", 7);
    usleep(50 * 1000);
    assert(rename(kRam, kOld) == 0);   // what the other process's rotation does
    FILE* f = fopen(kRam, "w");
    assert(f);
    fputs("other process\n", f);
    fclose(f);
    alog::write("after\n", 6);
    alog::stop(2000);
    const std::string ram = slurp(kRam), old = slurp(kOld);
    assert(old == "before\n");
    assert(ram == "other process\nafter\n");
    assert(alog::stats().ram_rotations == 0);
}

// A rotation that cannot happen (here: the directory is read-only, so the rename fails) leaves the current file
// where it is and drops what does not fit (counted). The first failure warns once, on the console and the copy target
// (the full RAM file cannot hold it); the first rotation that works opens the fresh file with what the streak cost,
// and the next streak warns again.
static void testRotationFails() {
    if (geteuid() == 0) return;   // root ignores the read-only directory
    clean();
    const char* const console = "/tmp/nbt_alog_test/console.log";
    alog::Config c = baseConfig();
    c.ram_max = 200;
    c.forced_path = kForced;
    c.console_fd = open(console, O_WRONLY | O_CREAT | O_APPEND, 0666);
    assert(c.console_fd >= 0);
    assert(alog::start(c));
    usleep(50 * 1000);   // copy target open (its "[Log] log file" line is in the RAM file now)
    const long opened = fileSize(kRam);
    assert(opened > 0 && opened < 150);
    const std::string first = std::string((size_t)(189 - opened), 'a') + "\n";   // 190 of 200 bytes
    alog::write(first.data(), first.size());
    usleep(50 * 1000);
    assert(chmod(kDir, 0555) == 0);
    alog::write("does not fit 0123456789012345678901234567\n", 42);
    usleep(50 * 1000);
    alog::write("still does not fit 012345678901234567890\n", 41);
    usleep(100 * 1000);
    assert(chmod(kDir, 0755) == 0);
    assert(fileSize(kRam) == 190 && fileSize(kOld) < 0);   // never unlinked or renamed away
    const char* const warn = "[Log] RAM log rotation failed (Permission denied): lines that don't fit are dropped";
    assert(count(slurp(console), warn) == 1);   // once per streak, however many batches fail
    assert(count(slurp(kForced), warn) == 1);
    alog::write("fits after a rotation 012345678901234567\n", 41);
    usleep(50 * 1000);
    const std::string fresh = slurp(kRam);
    const size_t nl = fresh.find('\n');
    assert(fresh.find("[Log] RAM log rotation works again after ") == 0);
    assert(fresh.find(" s: 2 line(s), 83 bytes dropped in that time\n") == nl - 44);
    assert(fresh.substr(nl + 1) == "fits after a rotation 012345678901234567\n");
    assert(fresh.find(warn) == std::string::npos);   // the console and the copy got it, so it is not repeated
    // Second streak: warns again.
    assert(chmod(kDir, 0555) == 0);
    const std::string big = std::string(99, 'b') + "\n";
    alog::write(big.data(), big.size());
    usleep(50 * 1000);
    assert(chmod(kDir, 0755) == 0);
    alog::write(big.data(), big.size());   // does not fit either: the rotation that works again
    alog::stop(2000);
    close(c.console_fd);
    assert(count(slurp(console), warn) == 2);
    assert(count(slurp(kForced), warn) == 2);
    assert(count(slurp(kForced), "1 line(s), 100 bytes dropped in that time") == 1);
    const alog::Stats st = alog::stats();
    assert(st.ram_rotations == 2 && st.ram_discarded == 183);
    assert(slurp(kOld).find("fits after a rotation") != std::string::npos);
}

// fflush(stdout) (alog::flush): the calling thread's unfinished line is queued at once.
static void testFlushPartialLine() {
    clean();
    alog::Config c = baseConfig();
    assert(alog::start(c));
    alog::write("waiting for Y... ", 17);
    alog::flush();
    usleep(50 * 1000);
    assert(slurp(kRam) == "waiting for Y... ");
    alog::write("done\n", 5);
    alog::stop(2000);
    assert(slurp(kRam) == "waiting for Y... done\n");
}

// Runs fn with fd 1 on path (crashDrain writes there), then puts stdout back.
static void withStdoutOn(const char* path, void (*fn)()) {
    fflush(stdout);
    const int saved = dup(1);
    FILE* f = fopen(path, "a");
    assert(saved >= 0 && f);
    dup2(fileno(f), 1);
    fclose(f);
    fn();
    dup2(saved, 1);
    close(saved);
}

static void crashReport() { alog::crashDrain("[CRASH] report\n", 15); }

// The crash report is never dropped: after stop() it goes to fd 1; with NBT_RAM_LOG=0 and no copy open it still
// goes to the RAM log file (fd 1 there), while the queued lines are not kept; the crashing thread's half line goes
// out before it.
static void testCrashReportAlwaysWritten() {
    clean();
    const char* const out = "/tmp/nbt_alog_test/stdout.log";
    alog::Config c = baseConfig();
    assert(alog::start(c));
    alog::stop(2000);
    withStdoutOn(out, &crashReport);
    assert(slurp(out) == "[CRASH] report\n");

    clean();
    struct Run {
        static void ramOff() {
            alog::Config c = baseConfig();
            c.ram_enabled = false;
            c.dup_stdio = true;   // fd 1 -> the RAM log, as when the plugin starts the daemon
            assert(alog::start(c));
            alog::write("queued, not kept\n", 17);
            alog::crashDrain("[CRASH] report\n", 15);
            alog::stop(2000);
        }
        static void halfLine() {
            alog::Config c = baseConfig();
            assert(alog::start(c));
            alog::write("half a li", 9);
            alog::crashDrain("[CRASH] report\n", 15);
            alog::stop(2000);
        }
    };
    withStdoutOn("/tmp/nbt_alog_test/ignored.log", &Run::ramOff);
    assert(slurp(kRam) == "[CRASH] report\n");
    clean();
    Run::halfLine();
    assert(slurp(kRam).find("half a li\n[CRASH] report\n") == 0);
}

int main() {
    testForcedFileRotation();
    testLateStickAndFinalCopy();
    testUrgentFlush();
    testRestartsAppend();
    testEarlierRunsCountTowardsLimit();
    testRamDisabled();
    testOtherProcessRotated();
    testRotationFails();
    testFlushPartialLine();
    testCrashReportAlwaysWritten();
    int rc = system("rm -rf /tmp/nbt_alog_test");
    (void)rc;
    printf("test_async_log: OK\n");
    return 0;
}
