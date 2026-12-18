// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_ASYNC_LOG_HPP
#define NBT_ASYNC_LOG_HPP

// Asynchronous daemon log: no thread that prints ever waits for a file.
//
// Car 2026-12-09: with "Save logs to USB" every printf was a synchronous write to the stick (stdout line-buffered on a
// USB file), so the audio mixer's own stats lines stalled it for ~95 ms every 10 s and up to 261 ms (the device ran dry
// in 18 of 136 intervals; none with the RAM log). The main loop also fsync'd the stick every 2 s.
//
//   printf (any thread) -> per-thread line buffer -> LogRing (256 KB, whole lines; full = the line is dropped and
//   counted, never waited for)
//   writer thread       -> wakes every 50 ms (or when the ring is half full) and appends to the RAM log
//                          /dev/shmem/nbt-aad.log; past 5 MB that file becomes nbt-aad.old.log and a fresh one starts
//                          (two files, at most ~10 MB). A restart appends to the same file: only the size limit
//                          rotates, so restarting nbt-aad does not push the earlier log out. Also echoes to a terminal /
//                          redirect the daemon was started on
//   copier thread       -> appends what is new in the RAM log to the USB stick (or NBT_LOG_FILE): it keeps its
//                          position in each RAM file and writes only the bytes added since the last copy, never a
//                          whole file again; every 2 s or once 64 KB are waiting, fsync every 2 s. Owns the stick
//                          checks (flag, mount), so a slow or stuck stick only ever stalls this thread. A stick
//                          plugged in later first catches up from this run's first line (as far as the two RAM files
//                          still hold it), then gets only new lines.
//
// Power-down: the head unit gives no signal before the power goes (its log ends without a shutdown), so at most the
// last ~2 s can be lost. A quit / SIGTERM triggers an immediate copy + fsync (urgentFlush) before the slow teardown,
// and stop() does a final bounded one. When the USB log has to close (setting off, stick gone) everything up to then
// is copied and fsync'd first.
//
// printf & co. reach write() through the linker's --wrap (log_wrap.cpp, daemon only); the crash handler drains the
// queue to the RAM log, then writes its report, then the copier's backlog goes to the stick (crashDrain()).

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

namespace nbt {
namespace alog {

struct Config {
    const char* ram_path;       // RAM log ("/dev/shmem/nbt-aad.log"); its predecessor is <name>.old.log
    long ram_max;               // per file (5 MB)
    bool ram_enabled;           // false (NBT_RAM_LOG=0): lines still go through the queue (and to the console) but
                                // are thrown away, unless a USB / NBT_LOG_FILE copy is open: then the RAM log is its
                                // staging file. A test point for the cost of the log files vs the queue itself.
    int console_fd;             // >= 0: also write here (terminal / user redirect); -1 = none
    bool dup_stdio;             // point fds 1 and 2 at the RAM log (raw writes, children, crash report)
    const char* forced_path;    // NBT_LOG_FILE: copy here instead of a USB stick (NULL = USB by the checkbox)
    bool (*usb_enabled)();      // "Save logs to USB" flag (NULL = never)
    void (*usb_off_detail)(char* out, size_t n);   // optional: why it read as off (logged when the USB log closes)
    const char* usb_root;       // where sticks are mounted ("/mnt")
    int usb_keep;               // NBT_USB_LOG_KEEP
    size_t ring_bytes;          // 256 KB
    uint32_t writer_ms;         // 50
    uint32_t copy_ms;           // 2000
    size_t copy_bytes;          // 65536
    uint32_t fsync_ms;          // 2000
    uint32_t stick_check_ms;    // 5000
    Config();
};

// main.cpp claims the single-instance control port before this, so a second start from the iDrive menu never opens
// the running daemon's log. Two writers on one RAM log (NBT_CTL=0, a restart during the old one's teardown, children
// on fd 1) are still safe: the size comes from the file, and a rotation renames only the file that is still current.
bool start(const Config& cfg);   // false: the RAM log could not be created (printf then goes to stdout as before)
bool active();

// Producers (any thread, never block). write() takes raw bytes; lines are assembled per thread up to '\n'.
void write(const char* s, size_t n);
int vprintf(const char* fmt, va_list ap);

// The daemon is quitting: copy everything to the stick and fsync now (returns at once; the copier does it).
void urgentFlush();
// fflush(stdout) from the daemon: the calling thread's unfinished line goes into the queue now.
void flush();
// Final drain: RAM log written, USB copied and fsync'd, threads stopped; at most max_ms. Later printf goes to fd 1.
void stop(uint32_t max_ms);

// Fatal signal (async-signal-safe, best effort): the queued bytes, the crashing thread's unfinished line, then last
// (the crash report), go to the RAM log (and the console); then the copier's backlog, report included, goes to the
// stick and is fsync'd. The report is never dropped: with NBT_RAM_LOG=0 and no copy it still goes to the RAM log
// file (queued lines do not), and before start() or after stop() it goes to fd 1.
void crashDrain(const char* last, size_t n);

struct Stats {
    uint64_t lines_dropped, bytes_dropped;
    uint64_t ram_bytes;       // written to the RAM log
    uint64_t ram_discarded;   // not written: NBT_RAM_LOG=0 without a copy open, or a rotation that failed
    uint64_t usb_bytes, usb_skipped;   // usb_skipped: bytes the copier was too far behind to copy
    uint32_t ram_rotations, usb_fsyncs;
};
Stats stats();

} // namespace alog
} // namespace nbt

#endif // NBT_ASYNC_LOG_HPP
