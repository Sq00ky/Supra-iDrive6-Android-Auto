// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Asynchronous daemon log (async_log.hpp has the design).
#include "async_log.hpp"
#include "log_ring.hpp"
#include "usb_log.hpp"

#include <errno.h>
#include <stdarg.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace nbt {
namespace alog {

Config::Config()
    : ram_path("/dev/shmem/nbt-aad.log"), ram_max(5L * 1024L * 1024L), ram_enabled(true), console_fd(-1), dup_stdio(false),
      forced_path(NULL), usb_enabled(NULL), usb_off_detail(NULL), usb_root("/mnt"), usb_keep(1), ring_bytes(256u * 1024u), writer_ms(50),
      copy_ms(2000), copy_bytes(65536), fsync_ms(2000), stick_check_ms(5000) {}

namespace {

const size_t kLineMax = 1024;      // per-thread line buffer: a longer line is queued in pieces
const size_t kChunk = 64u * 1024u; // writer / copier transfer size
const int kMaxFiles = 3;           // RAM files the copier may still read (current, old, one more while it reads)

struct RFile { int fd; uint32_t gen; uint64_t off; };

Config g_cfg;
LogRing* g_ring = NULL;
volatile bool g_active = false;

pthread_mutex_t g_mx;              // wake-ups and everything below
pthread_cond_t g_wcond, g_ccond, g_dcond;
bool g_wstop = false, g_cstop = false, g_urgent = false, g_kick = false;
bool g_inited = false;
bool g_wdone = false, g_cdone = false;   // under g_mx, announced on g_dcond
pthread_t g_writer, g_copier;
bool g_have_copier = false;

// RAM files (writer creates, copier reads)
volatile int g_ram_fd = -1;        // writer's append fd (crashDrain uses it)
long g_ram_used = 0;
uint32_t g_gen = 0;
RFile g_files[kMaxFiles];
int g_nfiles = 0;
bool g_copier_reading = false;
char g_old_path[256];

// copier
volatile int g_target_fd = -1;     // crashDrain uses it
char g_target_path[256];

// Rotation failure streak (writer thread only, except g_side* / g_rot_warn_shown: under g_mx). The first failure says
// so once; the first rotation that works again opens the fresh file with what the streak cost.
bool g_rot_failed = false;
int g_rot_errno = 0;               // why the last rotate() failed (captured before the rename-back / close)
uint64_t g_rot_since = 0;          // monoMs of the streak's first failure
uint64_t g_rot_lost_lines = 0, g_rot_lost_bytes = 0;
char g_rot_warn[200];              // the warning line, kept for the recovery if nobody could be told
size_t g_rot_warn_n = 0;
bool g_rot_warn_shown = false;     // the console or the copy target got it
// A line for the copy target that is not in the RAM file (the full file cannot hold it): the copier writes it
// after it has caught up, so it never lands inside a chunk and the writer never waits on the stick.
char g_side[200];
size_t g_side_n = 0;

Stats g_stats;
uint64_t g_pending = 0;            // RAM bytes since the last kick of the copier

pthread_key_t g_key;
bool g_key_ok = false;
struct LineBuf { size_t n; char b[kLineMax]; };

uint64_t monoMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

void waitMs(pthread_cond_t* c, uint32_t ms) {   // g_mx held
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    ts.tv_sec += ms / 1000u;
    ts.tv_nsec += (long)(ms % 1000u) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) { ts.tv_sec += 1; ts.tv_nsec -= 1000000000L; }
    pthread_cond_timedwait(c, &g_mx, &ts);
}

void setDone(bool* flag) {
    pthread_mutex_lock(&g_mx);
    *flag = true;
    pthread_cond_broadcast(&g_dcond);
    pthread_mutex_unlock(&g_mx);
}

// Waits until *flag or t0 + max_ms (monotonic).
bool waitDone(bool* flag, uint64_t t0, uint32_t max_ms) {
    pthread_mutex_lock(&g_mx);
    for (;;) {
        const uint64_t now = monoMs();
        if (*flag || now - t0 >= max_ms) break;
        waitMs(&g_dcond, (uint32_t)(t0 + max_ms - now));
    }
    const bool done = *flag;
    pthread_mutex_unlock(&g_mx);
    return done;
}

bool writeAll(int fd, const char* p, size_t n) {
    while (n) {
        ssize_t w = ::write(fd, p, n);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return false;
        p += w;
        n -= (size_t)w;
    }
    return true;
}

void push(const char* s, size_t n) {
    bool half = false;
    if (!g_ring->push(s, n, &half) || !half) return;
    pthread_mutex_lock(&g_mx);
    pthread_cond_signal(&g_wcond);
    pthread_mutex_unlock(&g_mx);
}

void flushLine(LineBuf* lb) {
    if (lb && lb->n) { push(lb->b, lb->n); lb->n = 0; }
}

void lineBufDtor(void* p) {   // a thread exits: its unfinished line still goes out
    LineBuf* lb = static_cast<LineBuf*>(p);
    if (g_active) flushLine(lb);
    free(lb);
}

LineBuf* lineBuf() {
    if (!g_key_ok) return NULL;
    LineBuf* lb = static_cast<LineBuf*>(pthread_getspecific(g_key));
    if (!lb) {
        lb = static_cast<LineBuf*>(malloc(sizeof(LineBuf)));
        if (!lb) return NULL;
        lb->n = 0;
        pthread_setspecific(g_key, lb);
    }
    return lb;
}

// ---- writer ------------------------------------------------------------------------------------------------------

int openRam(const char* path, bool trunc) {
    return open(path, O_WRONLY | O_CREAT | O_APPEND | (trunc ? O_TRUNC : 0), 0666);
}

void addFile(int rfd, uint64_t off) {   // g_mx held; off: where the copier starts
    RFile f;
    f.fd = rfd; f.gen = ++g_gen; f.off = off;
    if (g_nfiles == kMaxFiles) {   // only when the copier holds the oldest: drop the one after it
        struct stat st;            // what the copier had not copied from it is lost on USB (bytes, like below)
        if (g_target_fd >= 0 && fstat(g_files[1].fd, &st) == 0 && (uint64_t)st.st_size > g_files[1].off)
            g_stats.usb_skipped += (uint64_t)st.st_size - g_files[1].off;
        close(g_files[1].fd);
        for (int i = 1; i + 1 < g_nfiles; ++i) g_files[i] = g_files[i + 1];
        --g_nfiles;
    }
    g_files[g_nfiles++] = f;
    // Keep two (current + old) unless the copier is reading the oldest; with no USB target it never is.
    while (g_nfiles > 2 && !(g_copier_reading)) {
        if (g_target_fd >= 0) {   // the copier was behind by a whole file: what it had not copied is lost on USB
            struct stat st;
            if (fstat(g_files[0].fd, &st) == 0 && (uint64_t)st.st_size > g_files[0].off)
                g_stats.usb_skipped += (uint64_t)st.st_size - g_files[0].off;
        }
        close(g_files[0].fd);
        for (int i = 0; i + 1 < g_nfiles; ++i) g_files[i] = g_files[i + 1];
        --g_nfiles;
    }
}

long fdSize(int fd) {
    struct stat st;
    return fstat(fd, &st) == 0 ? (long)st.st_size : -1;
}

// The writer has a line the RAM file cannot take: the console now, the copy target through the copier. false: neither
// is there (the caller keeps the line for later).
bool sideLine(const char* s, size_t n) {
    bool told = false;
    if (g_cfg.console_fd >= 0) told = writeAll(g_cfg.console_fd, s, n);
    pthread_mutex_lock(&g_mx);
    if (g_target_fd >= 0) {
        if (n > sizeof(g_side)) n = sizeof(g_side);
        memcpy(g_side, s, n);
        g_side_n = n;
        g_kick = true;
        pthread_cond_signal(&g_ccond);
    }
    if (told) g_rot_warn_shown = true;
    pthread_mutex_unlock(&g_mx);
    return told;
}

// ramWrite dropped `lost` bytes (the end of a batch) because rotate() failed. The first time in a streak: one warning.
void rotationFailed(const char* lost, size_t n) {
    uint64_t lines = 0;
    for (size_t i = 0; i < n; ++i) if (lost[i] == '\n') ++lines;
    if (n && lost[n - 1] != '\n') ++lines;   // an unfinished last piece counts as a line too
    g_rot_lost_lines += lines;
    g_rot_lost_bytes += n;
    if (g_rot_failed) return;
    g_rot_failed = true;
    g_rot_since = monoMs();
    int k = snprintf(g_rot_warn, sizeof(g_rot_warn), "[Log] RAM log rotation failed (%s): lines that don't fit are "
                     "dropped until it works again\n", strerror(g_rot_errno));
    g_rot_warn_n = k > 0 ? ((size_t)k < sizeof(g_rot_warn) ? (size_t)k : sizeof(g_rot_warn) - 1) : 0;
    pthread_mutex_lock(&g_mx);
    g_rot_warn_shown = false;
    pthread_mutex_unlock(&g_mx);
    sideLine(g_rot_warn, g_rot_warn_n);
}

// First lines of the fresh file after a failure streak: the warning if nobody got it, then what the streak cost.
// Returns the bytes written.
size_t rotationRecovered() {
    pthread_mutex_lock(&g_mx);
    const bool shown = g_rot_warn_shown;
    g_side_n = 0;   // not delivered yet: the RAM file has it now
    pthread_mutex_unlock(&g_mx);
    char m[400];
    size_t len = 0;
    if (!shown && g_rot_warn_n <= sizeof(m)) { memcpy(m, g_rot_warn, g_rot_warn_n); len = g_rot_warn_n; }
    const uint64_t ms = monoMs() - g_rot_since;
    int k = snprintf(m + len, sizeof(m) - len, "[Log] RAM log rotation works again after %llu.%llu s: %llu line(s), "
                     "%llu bytes dropped in that time\n", (unsigned long long)(ms / 1000),
                     (unsigned long long)(ms % 1000 / 100), (unsigned long long)g_rot_lost_lines,
                     (unsigned long long)g_rot_lost_bytes);
    if (k > 0) len += (size_t)k < sizeof(m) - len ? (size_t)k : sizeof(m) - len - 1;
    g_rot_failed = false;
    g_rot_lost_lines = g_rot_lost_bytes = 0;
    if (g_cfg.console_fd >= 0) writeAll(g_cfg.console_fd, m, len);
    if (!writeAll(g_ram_fd, m, len)) return 0;
    g_ram_used += (long)len;
    return len;
}

// The RAM log is shared: a second nbt-aad (NBT_CTL=0, or a restart while the old one is still in its teardown) and
// children started with fd 1 (system()) append to the same file. So the size comes from the file, not from a count of
// our own bytes, and a rotation only renames the file if it is still the one at ram_path; if another process rotated
// first, this one just opens the new file. rename() replaces nbt-aad.old.log in one step, and never touches the
// file we write to unless it moves it away; if the fresh file cannot be created, it is moved back. false: no new
// file (keep appending to the current one).
bool rotate() {
    struct stat cur, at_path;
    const bool ours = fstat(g_ram_fd, &cur) == 0 && stat(g_cfg.ram_path, &at_path) == 0 &&
                      cur.st_ino == at_path.st_ino && cur.st_dev == at_path.st_dev;
    if (ours && rename(g_cfg.ram_path, g_old_path) != 0) { g_rot_errno = errno; return false; }
    int fd = openRam(g_cfg.ram_path, false);   // no truncation: another process may already have written to it
    if (fd < 0) {
        g_rot_errno = errno;   // before the rename-back can overwrite it
        if (ours) rename(g_old_path, g_cfg.ram_path);
        return false;
    }
    int rfd = open(g_cfg.ram_path, O_RDONLY);
    if (g_cfg.dup_stdio) { dup2(fd, 1); dup2(fd, 2); }
    close(g_ram_fd);
    g_ram_fd = fd;
    const long sz = fdSize(fd);
    g_ram_used = sz > 0 ? sz : 0;
    size_t said = 0;
    if (g_rot_failed) said = rotationRecovered();
    pthread_mutex_lock(&g_mx);
    g_stats.ram_bytes += said;
    if (ours) ++g_stats.ram_rotations;
    if (rfd >= 0) addFile(rfd, 0);
    pthread_mutex_unlock(&g_mx);
    return true;
}

// Before each batch (two stat calls on the RAM disk): if our file is no longer the one at ram_path (another process
// rotated it, or it was deleted), move to the file that is there now; then take the real size of the file.
void syncRamFile() {
    struct stat cur, at_path;
    if (fstat(g_ram_fd, &cur) != 0) return;
    if (stat(g_cfg.ram_path, &at_path) != 0 || cur.st_ino != at_path.st_ino || cur.st_dev != at_path.st_dev) {
        if (rotate()) return;   // rotate() took the new file's size
    }
    g_ram_used = (long)cur.st_size;
}

bool ramWanted() {   // NBT_RAM_LOG=0: only as the staging file of an open USB / NBT_LOG_FILE copy
    if (g_cfg.ram_enabled) return true;
    pthread_mutex_lock(&g_mx);
    const bool copying = g_target_fd >= 0;
    pthread_mutex_unlock(&g_mx);
    return copying;
}

void ramWrite(const char* p, size_t n) {
    if (g_cfg.console_fd >= 0) writeAll(g_cfg.console_fd, p, n);
    if (g_ram_fd < 0) return;
    if (!ramWanted()) {   // NBT_RAM_LOG=0 and no copy open: thrown away (counted apart, not as logged)
        pthread_mutex_lock(&g_mx);
        g_stats.ram_discarded += n;
        pthread_mutex_unlock(&g_mx);
        return;
    }
    syncRamFile();
    // Never past ram_max per file: what fits, up to its last whole line, then a fresh file for the rest.
    const char* q = p;
    size_t left = n;
    size_t written = 0;
    while (left) {
        const size_t room = g_ram_used < g_cfg.ram_max ? (size_t)(g_cfg.ram_max - g_ram_used) : 0;
        size_t k = left;
        if (k > room) {
            k = 0;
            for (size_t i = room; i > 0; --i) if (q[i - 1] == '\n') { k = i; break; }
            if (!k && g_ram_used == 0) k = room;   // one line longer than a whole file: cut it
        }
        if (k && writeAll(g_ram_fd, q, k)) { g_ram_used += (long)k; written += k; }
        q += k;
        left -= k;
        if (left && !rotate() && g_ram_used) {   // could not rotate: drop the rest rather than overrun
            rotationFailed(q, left);
            break;
        }
    }
    pthread_mutex_lock(&g_mx);
    g_stats.ram_bytes += written;
    g_stats.ram_discarded += n - written;
    g_pending += written;
    if (g_pending >= g_cfg.copy_bytes && g_target_fd >= 0) {   // size bucket full: copy before the interval ends
        g_pending = 0;
        g_kick = true;
        pthread_cond_signal(&g_ccond);
    }
    pthread_mutex_unlock(&g_mx);
}

// Empties the queue into the RAM log; lines dropped since the last pop are counted and said right after the lines
// that did fit. The writer thread, and stop() once the writer is gone.
void drainRing(char* buf, size_t size) {
    uint32_t dl = 0;
    uint64_t db = 0;
    size_t n;
    while ((n = g_ring->pop(buf, size, &dl, &db)) > 0 || dl) {
        if (n) ramWrite(buf, n);
        if (dl) {
            char m[128];
            int k = snprintf(m, sizeof(m), "[Log] queue full: %u line(s), %llu bytes dropped\n", dl,
                             (unsigned long long)db);
            pthread_mutex_lock(&g_mx);
            g_stats.lines_dropped += dl;
            g_stats.bytes_dropped += db;
            pthread_mutex_unlock(&g_mx);
            if (k > 0) ramWrite(m, (size_t)k);
            dl = 0;
        }
    }
}

void* writerMain(void*) {
    char* buf = static_cast<char*>(malloc(kChunk));
    for (;;) {
        pthread_mutex_lock(&g_mx);
        if (!g_wstop && g_ring->used() == 0) waitMs(&g_wcond, g_cfg.writer_ms);
        const bool stopping = g_wstop;
        pthread_mutex_unlock(&g_mx);
        drainRing(buf, kChunk);
        if (stopping) break;
    }
    free(buf);
    setDone(&g_wdone);
    return NULL;
}

// ---- copier ------------------------------------------------------------------------------------------------------

void say(const char* fmt, ...) {   // a log line from the copier itself, through the queue like any other
    char line[320];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n > 0) push(line, (size_t)n < sizeof(line) ? (size_t)n : sizeof(line) - 1);
}

void closeTarget() {
    if (g_target_fd < 0) return;
    pthread_mutex_lock(&g_mx);
    const int fd = g_target_fd;
    g_target_fd = -1;
    pthread_mutex_unlock(&g_mx);
    close(fd);
}

// Copies what the RAM log holds beyond the copier's position. false: the target failed (closed).
bool copyAll(char* buf, uint64_t* dirty) {
    for (;;) {
        pthread_mutex_lock(&g_mx);
        if (!g_nfiles || g_target_fd < 0) { pthread_mutex_unlock(&g_mx); return g_target_fd >= 0; }
        RFile f = g_files[0];
        g_copier_reading = true;
        pthread_mutex_unlock(&g_mx);
        ssize_t n = pread(f.fd, buf, kChunk, (off_t)f.off);
        bool ok = true;
        if (n > 0) ok = writeAll(g_target_fd, buf, (size_t)n);
        pthread_mutex_lock(&g_mx);
        g_copier_reading = false;
        if (n > 0 && ok) {
            g_files[0].off += (uint64_t)n;
            g_stats.usb_bytes += (uint64_t)n;
            *dirty += (uint64_t)n;
        }
        const bool more_files = g_nfiles > 1;
        if (n == 0 && more_files) {   // this file is done and a newer one exists
            close(g_files[0].fd);
            for (int i = 0; i + 1 < g_nfiles; ++i) g_files[i] = g_files[i + 1];
            --g_nfiles;
        }
        pthread_mutex_unlock(&g_mx);
        if (!ok) {
            say("[Log] USB log: write to %s failed (%s): closed\n", g_target_path, strerror(errno));
            closeTarget();
            return false;
        }
        if (n < 0) return true;
        if (n == 0 && !more_files) return true;
    }
}

// After copyAll: a line the writer could not put into the RAM file (sideLine).
void writeSide(uint64_t* dirty) {
    char line[sizeof(g_side)];
    pthread_mutex_lock(&g_mx);
    const size_t n = g_side_n;
    memcpy(line, g_side, n);
    g_side_n = 0;
    pthread_mutex_unlock(&g_mx);
    if (!n || g_target_fd < 0 || !writeAll(g_target_fd, line, n)) return;
    *dirty += n;
    pthread_mutex_lock(&g_mx);
    g_rot_warn_shown = true;
    pthread_mutex_unlock(&g_mx);
}

void doFsync(uint64_t* dirty, uint64_t* last) {
    if (g_target_fd >= 0 && *dirty) {
        fsync(g_target_fd);
        pthread_mutex_lock(&g_mx);
        ++g_stats.usb_fsyncs;
        pthread_mutex_unlock(&g_mx);
    }
    *dirty = 0;
    *last = monoMs();
}

bool openTarget(const char* path, const char* why) {
    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) return false;
    snprintf(g_target_path, sizeof(g_target_path), "%s", path);
    char head[400];
    int k = snprintf(head, sizeof(head), "---- nbt-aad log appended to %s (%s; new lines from the RAM log %s appended "
                     "every %u ms, fsync every %u ms) ----\n", path, why, g_cfg.ram_path, g_cfg.copy_ms, g_cfg.fsync_ms);
    if (k > 0) writeAll(fd, head, (size_t)k);
    pthread_mutex_lock(&g_mx);
    g_target_fd = fd;
    pthread_mutex_unlock(&g_mx);
    return true;
}

// Every stick_check_ms: open / keep / close the target. Before closing a target that is still writable, the rest of
// the log is copied and fsync'd (the setting reads as off while the head unit shuts down).
void checkTarget(char* buf, uint64_t* dirty, uint64_t* last_fsync) {
    if (g_cfg.forced_path) {
        if (g_target_fd < 0 && openTarget(g_cfg.forced_path, "NBT_LOG_FILE"))
            say("[Log] log file %s: copying the RAM log there\n", g_cfg.forced_path);
        return;
    }
    const bool on = g_cfg.usb_enabled && g_cfg.usb_enabled();
    if (g_target_fd >= 0) {
        char dir[256];
        snprintf(dir, sizeof(dir), "%s", g_target_path);
        char* slash = strrchr(dir, '/');
        if (slash) *slash = 0;
        const bool dir_ok = usblog::isWritableDir(dir);
        if (on && dir_ok) return;
        if (dir_ok) {   // setting off: what was logged until now still goes to the stick (appended), then it closes
            char why[200] = "";
            if (g_cfg.usb_off_detail) g_cfg.usb_off_detail(why, sizeof(why));
            say("[Log] Save logs to USB reads as off%s%s%s: copying the lines logged so far, then the USB log closes\n",
                why[0] ? " (" : "", why, why[0] ? ")" : "");
            copyAll(buf, dirty);
            doFsync(dirty, last_fsync);
        } else {
            say("[Log] USB stick gone: USB log closed\n");
        }
        closeTarget();
        return;
    }
    if (!on) return;
    char stick[128];
    if (!usblog::findStick(stick, sizeof(stick), g_cfg.usb_root)) return;
    char path[256];
    usblog::logPath(path, sizeof(path), stick, usblog::kDaemonName, usblog::kMaxBytes, g_cfg.usb_keep);
    if (openTarget(path, "Save logs to USB"))
        say("[Log] Save logs to USB: copying the RAM log to %s (from where it last stopped, or from the start)\n", path);
}

void* copierMain(void*) {
    char* buf = static_cast<char*>(malloc(kChunk));
    uint64_t dirty = 0, last_fsync = monoMs(), last_check = monoMs();
    checkTarget(buf, &dirty, &last_fsync);   // at once: lines from the first second reach the stick too
    for (;;) {
        pthread_mutex_lock(&g_mx);
        if (!g_cstop && !g_urgent && !g_kick) waitMs(&g_ccond, g_cfg.copy_ms);
        const bool stopping = g_cstop, urgent = g_urgent;
        g_urgent = g_kick = false;
        g_pending = 0;
        pthread_mutex_unlock(&g_mx);
        const uint64_t now = monoMs();
        if (now - last_check >= g_cfg.stick_check_ms || (g_target_fd < 0 && g_cfg.forced_path)) {
            last_check = now;
            checkTarget(buf, &dirty, &last_fsync);
        }
        if (g_target_fd >= 0) {
            copyAll(buf, &dirty);
            writeSide(&dirty);
            if (urgent || stopping || monoMs() - last_fsync >= g_cfg.fsync_ms) doFsync(&dirty, &last_fsync);
        }
        if (stopping) break;
    }
    closeTarget();
    free(buf);
    setDone(&g_cdone);
    return NULL;
}

} // namespace

bool start(const Config& cfg) {
    if (g_active) return true;
    g_cfg = cfg;
    snprintf(g_old_path, sizeof(g_old_path), "%s", cfg.ram_path);
    {   // <name>.log -> <name>.old.log (usb_log.hpp naming)
        size_t l = strlen(g_old_path);
        if (l > 4 && strcmp(g_old_path + l - 4, ".log") == 0) g_old_path[l - 4] = 0;
        strncat(g_old_path, ".old.log", sizeof(g_old_path) - strlen(g_old_path) - 1);
    }
    // Earlier runs' lines stay and this run goes after them: only a full file rotates (ramWrite), so restarts never
    // push a log out. The copier starts at this run's first line; earlier runs are not copied to USB again.
    int fd = openRam(cfg.ram_path, false);
    if (fd < 0) return false;
    int rfd = open(cfg.ram_path, O_RDONLY);
    struct stat st;
    long used = fstat(fd, &st) == 0 ? (long)st.st_size : 0;
    char last = '\n';
    if (used > 0 && rfd >= 0 && pread(rfd, &last, 1, (off_t)used - 1) == 1 && last != '\n' && writeAll(fd, "\n", 1))
        ++used;   // the last run was killed inside a line
    if (!g_inited) {   // once per process (start after stop reuses them)
        pthread_mutex_init(&g_mx, NULL);
        pthread_condattr_t ca;
        pthread_condattr_init(&ca);
        pthread_condattr_setclock(&ca, CLOCK_MONOTONIC);
        pthread_cond_init(&g_wcond, &ca);
        pthread_cond_init(&g_ccond, &ca);
        pthread_cond_init(&g_dcond, &ca);
        pthread_condattr_destroy(&ca);
        g_inited = true;
    }
    memset(&g_stats, 0, sizeof(g_stats));
    g_pending = 0;
    g_ram_fd = fd;
    g_ram_used = used;
    g_nfiles = 0;
    g_gen = 0;
    g_copier_reading = false;
    g_rot_failed = g_rot_warn_shown = false;
    g_rot_lost_lines = g_rot_lost_bytes = 0;
    g_rot_warn_n = g_side_n = 0;
    if (rfd >= 0) addFile(rfd, (uint64_t)used);
    g_wstop = g_cstop = g_urgent = g_kick = false;
    g_wdone = g_cdone = false;
    delete g_ring;   // from an earlier start (tests); stop() keeps it for a late crashDrain
    g_ring = new LogRing(cfg.ring_bytes);
    if (!g_key_ok) g_key_ok = pthread_key_create(&g_key, &lineBufDtor) == 0;
    if (cfg.dup_stdio) { dup2(fd, 1); dup2(fd, 2); }
    if (pthread_create(&g_writer, NULL, &writerMain, NULL) != 0) {
        close(fd);
        g_ram_fd = -1;
        return false;
    }
    g_have_copier = pthread_create(&g_copier, NULL, &copierMain, NULL) == 0;
    g_active = true;
    return true;
}

bool active() { return g_active; }

void write(const char* s, size_t n) {
    if (!g_active || !n) return;
    LineBuf* lb = lineBuf();
    if (!lb) { push(s, n); return; }
    while (n) {
        const char* nl = static_cast<const char*>(memchr(s, '\n', n));
        size_t take = nl ? (size_t)(nl - s) + 1 : n;
        while (take) {
            size_t room = kLineMax - lb->n;
            size_t k = take < room ? take : room;
            memcpy(lb->b + lb->n, s, k);
            lb->n += k;
            s += k; n -= k; take -= k;
            if (lb->n == kLineMax) flushLine(lb);
        }
        if (nl) flushLine(lb);
    }
}

int vprintf(const char* fmt, va_list ap) {
    char small[512];
    va_list cp;
    va_copy(cp, ap);
    int n = vsnprintf(small, sizeof(small), fmt, cp);
    va_end(cp);
    if (n < 0) return n;
    if ((size_t)n < sizeof(small)) { write(small, (size_t)n); return n; }
    char* big = static_cast<char*>(malloc((size_t)n + 1));
    if (!big) { write(small, sizeof(small) - 1); return n; }
    va_copy(cp, ap);
    vsnprintf(big, (size_t)n + 1, fmt, cp);
    va_end(cp);
    write(big, (size_t)n);
    free(big);
    return n;
}

void urgentFlush() {
    if (!g_active) return;
    flushLine(lineBuf());
    pthread_mutex_lock(&g_mx);
    pthread_cond_signal(&g_wcond);
    g_urgent = true;
    pthread_cond_signal(&g_ccond);
    pthread_mutex_unlock(&g_mx);
}

void stop(uint32_t max_ms) {
    if (!g_active) return;
    flushLine(lineBuf());
    const uint64_t t0 = monoMs();
    pthread_mutex_lock(&g_mx);
    g_wstop = true;
    pthread_cond_signal(&g_wcond);
    pthread_mutex_unlock(&g_mx);
    const bool wdone = waitDone(&g_wdone, t0, max_ms);
    g_active = false;   // from here printf goes straight to fd 1 (the RAM log)
    if (wdone) {        // anything queued after the writer's last look
        char buf[4096];
        drainRing(buf, sizeof(buf));
        pthread_join(g_writer, NULL);
    }
    if (g_have_copier) {
        pthread_mutex_lock(&g_mx);
        g_cstop = true;
        pthread_cond_signal(&g_ccond);
        pthread_mutex_unlock(&g_mx);
    }
    const bool cdone = !g_have_copier || waitDone(&g_cdone, t0, max_ms);
    if (g_have_copier && cdone) pthread_join(g_copier, NULL);
    if (wdone && cdone) {   // both gone: release the files (fd 1/2 keep the RAM log open)
        for (int i = 0; i < g_nfiles; ++i) close(g_files[i].fd);
        g_nfiles = 0;
        close(g_ram_fd);
        g_ram_fd = -1;
    }
}

void flush() {
    if (g_active) flushLine(lineBuf());
}

void crashDrain(const char* last, size_t n) {
    ssize_t w;
    if (!g_active || !g_ring) {   // not started, or after stop(): fd 1 is the RAM log (dup_stdio) or the old stdout
        if (n) w = ::write(1, last, n);
        (void)w;
        return;
    }
    // Queued lines go to the RAM log only when it is kept (NBT_RAM_LOG=0 without a copy throws them away); the report
    // itself always goes somewhere: the RAM log, else fd 1 when it points there (dup_stdio), and the console.
    const int ram = !g_cfg.ram_enabled && g_target_fd < 0 ? -1 : g_ram_fd >= 0 ? g_ram_fd : 1;
    const int report = ram >= 0 ? ram : g_cfg.dup_stdio ? 1 : -1;
    const char *a, *b;
    size_t an, bn;
    g_ring->spans(&a, &an, &b, &bn);
    // The crashing thread's unfinished line (printf without '\n' yet): no allocation here, only a lookup.
    const LineBuf* lb = g_key_ok ? static_cast<const LineBuf*>(pthread_getspecific(g_key)) : NULL;
    const size_t ln = lb ? lb->n : 0;
    const int fds[2] = { report, g_cfg.console_fd };
    const bool queued[2] = { ram >= 0, true };   // the console gets every line anyway (ramWrite)
    for (int i = 0; i < 2; ++i) {
        if (fds[i] < 0) continue;
        if (queued[i]) {
            if (an) w = ::write(fds[i], a, an);
            if (bn) w = ::write(fds[i], b, bn);
            if (ln) { w = ::write(fds[i], lb->b, ln); w = ::write(fds[i], "\n", 1); }
        }
        if (n) w = ::write(fds[i], last, n);
        (void)w;
    }
    const int t = g_target_fd;
    if (t < 0) return;
    // The copier's backlog (at most 1 MB): from its position in each RAM file still listed.
    char buf[4096];
    size_t budget = 1024u * 1024u;
    for (int i = 0; i < g_nfiles && budget; ++i) {
        off_t off = (off_t)g_files[i].off;
        for (;;) {
            ssize_t r = pread(g_files[i].fd, buf, sizeof(buf) < budget ? sizeof(buf) : budget, off);
            if (r <= 0) break;
            ssize_t w = ::write(t, buf, (size_t)r);
            if (w <= 0) return;
            off += r;
            budget -= (size_t)r;
            if (!budget) break;
        }
    }
    fsync(t);
}

Stats stats() {
    Stats s;
    if (!g_inited) { memset(&s, 0, sizeof(s)); return s; }
    pthread_mutex_lock(&g_mx);
    s = g_stats;
    pthread_mutex_unlock(&g_mx);
    return s;
}

} // namespace alog
} // namespace nbt
