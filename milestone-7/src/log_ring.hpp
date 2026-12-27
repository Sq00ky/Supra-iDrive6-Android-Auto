// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_LOG_RING_HPP
#define NBT_LOG_RING_HPP

// The log queue between the threads that print and the log writer (async_log.cpp). A fixed byte ring: push() copies
// one printf's output in whole or not at all (full: dropped and counted, never waits for space), pop() takes the oldest
// bytes out. The mutex is held only for the memcpy, never for I/O, so a printing thread waits at most for another
// thread's copy of one line. Producers ask for a wake-up (wantWake) once the ring is half full.

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace nbt {

class LogRing {
public:
    explicit LogRing(size_t capacity)
        : buf_(new char[capacity]), cap_(capacity), head_(0), used_(0), dropped_lines_(0), dropped_bytes_(0),
          pushed_bytes_(0) {
        pthread_mutex_init(&lock_, NULL);
    }
    ~LogRing() { pthread_mutex_destroy(&lock_); delete[] buf_; }

    // Any thread. Returns false (and counts the drop) when n bytes do not fit. *half: the ring is now at least half
    // full (the caller wakes the writer).
    bool push(const char* s, size_t n, bool* half = NULL) {
        if (half) *half = false;
        if (!n) return true;
        pthread_mutex_lock(&lock_);
        if (n > cap_ - used_) {
            ++dropped_lines_;
            dropped_bytes_ += n;
            pthread_mutex_unlock(&lock_);
            return false;
        }
        size_t tail = (head_ + used_) % cap_;
        const size_t first = n < cap_ - tail ? n : cap_ - tail;
        memcpy(buf_ + tail, s, first);
        if (n > first) memcpy(buf_, s + first, n - first);
        used_ += n;
        pushed_bytes_ += n;
        if (half) *half = used_ * 2 >= cap_;
        pthread_mutex_unlock(&lock_);
        return true;
    }

    // Writer thread: up to max bytes of the oldest data into out; returns the count. *dl / *db: lines and bytes dropped
    // since the last pop (then reset), so the writer can say so right after the lines that did fit.
    size_t pop(char* out, size_t max, uint32_t* dl = NULL, uint64_t* db = NULL) {
        pthread_mutex_lock(&lock_);
        const size_t n = used_ < max ? used_ : max;
        const size_t first = n < cap_ - head_ ? n : cap_ - head_;
        memcpy(out, buf_ + head_, first);
        if (n > first) memcpy(out + first, buf_, n - first);
        head_ = (head_ + n) % cap_;
        used_ -= n;
        if (dl) { *dl = dropped_lines_; dropped_lines_ = 0; }
        if (db) { *db = dropped_bytes_; dropped_bytes_ = 0; }
        pthread_mutex_unlock(&lock_);
        return n;
    }

    // Crash path (async-signal-safe: no lock, the crashing thread may hold it): the queued bytes as up to two spans.
    // Best effort: a push in progress on another thread may be half copied.
    void spans(const char** a, size_t* an, const char** b, size_t* bn) const {
        const size_t used = used_, head = head_;
        const size_t first = used < cap_ - head ? used : cap_ - head;
        *a = buf_ + head; *an = first;
        *b = buf_; *bn = used - first;
    }

    size_t used() { pthread_mutex_lock(&lock_); size_t u = used_; pthread_mutex_unlock(&lock_); return u; }
    size_t capacity() const { return cap_; }
    uint64_t pushedBytes() { pthread_mutex_lock(&lock_); uint64_t p = pushed_bytes_; pthread_mutex_unlock(&lock_); return p; }

private:
    LogRing(const LogRing&);
    LogRing& operator=(const LogRing&);
    char* buf_;
    size_t cap_;
    volatile size_t head_, used_;
    uint32_t dropped_lines_;
    uint64_t dropped_bytes_, pushed_bytes_;
    pthread_mutex_t lock_;
};

} // namespace nbt

#endif // NBT_LOG_RING_HPP
