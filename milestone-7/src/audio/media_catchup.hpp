// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef AUDIO_MEDIA_CATCHUP_HPP
#define AUDIO_MEDIA_CATCHUP_HPP

#include <stdint.h>

namespace nbt {

// Media backlog catch-up when drift correction is off (by default with the Entertainment input at 48 kHz, or
// NBT_BROWSER_DRIFT=0): media is copied without resampling, so nothing
// holds the queue level. It grows after every dry-out (the phone rebuilds its lead: car 2026-12-11, ~720 -> ~1400 ms)
// and with the clock difference (+110 ppm that drive, ~0.4 s an hour). Past ~1000 ms every ack is forced and the
// latency stays.
//
// For the first learn_ms of a media stream it learns the level the phone keeps (smoothed, capped at max_target_ms so
// acks stay under the 1000 ms force). Then, when the smoothed queue is more than start_ms above that level, it asks
// for catchup_ppm (play slightly fast through the resampler: 5000 ppm = 0.5 %, ~9 cents) until the queue is back within
// stop_ms, then for 0 again (the caller returns to copying). A raw queue more than hard_ms above the level (e.g. the
// route-build stall) is dropped in one go instead, at most once per hard_gap_ms: that skip falls inside a dropout.
// Only one direction: a shrinking queue (phone slower than the car) is left to the phone, which refills after a
// dry-out.
struct MediaCatchupConfig {
    uint32_t learn_ms, smooth_ms, min_target_ms, max_target_ms, start_ms, stop_ms, hard_ms, hard_gap_ms;
    int32_t catchup_ppm;
    MediaCatchupConfig()
        : learn_ms(10000), smooth_ms(1000), min_target_ms(100), max_target_ms(900), start_ms(150), stop_ms(20),
          hard_ms(1000), hard_gap_ms(15000), catchup_ppm(5000) {}
};

class MediaCatchup {
public:
    struct Action {
        int32_t ppm;       // trim to apply now (0 or catchup_ppm)
        double drop_ms;    // > 0: drop this much of the oldest media now (hard drop)
        bool started;      // a catch-up began on this block (for the log)
        bool finished;     // a catch-up ended on this block
    };

    MediaCatchup() : catchups_(0), hard_drops_(0), active_ms_total_(0) { reset(); }
    void configure(const MediaCatchupConfig& c) { cfg_ = c; reset(); }
    const MediaCatchupConfig& config() const { return cfg_; }

    // Stream start / stop / session end. Keeps the counters.
    void reset() {
        started_ = false;
        learning_ = true;
        active_ = false;
        t_start_ = t_last_ = t_active_ = last_hard_ = 0;
        ema_ = target_ = 0.0;
    }

    // One mixer block while media plays: fill_ms = queued media (ring + converted) in ms of audio.
    Action update(double fill_ms, uint64_t now_ms) {
        Action a;
        a.ppm = 0; a.drop_ms = 0.0; a.started = a.finished = false;
        if (!started_) {
            started_ = true;
            t_start_ = t_last_ = now_ms;
            ema_ = fill_ms;
        } else {
            const double dt = (double)(now_ms - t_last_);
            t_last_ = now_ms;
            const double k = cfg_.smooth_ms ? dt / ((double)cfg_.smooth_ms + dt) : 1.0;
            ema_ += k * (fill_ms - ema_);
        }
        if (learning_) {
            if (now_ms - t_start_ < cfg_.learn_ms) return a;
            learning_ = false;
            target_ = ema_;
            if (target_ < cfg_.min_target_ms) target_ = cfg_.min_target_ms;
            if (target_ > cfg_.max_target_ms) target_ = cfg_.max_target_ms;
        }
        if (cfg_.hard_ms && fill_ms > target_ + cfg_.hard_ms && (!last_hard_ || now_ms - last_hard_ >= cfg_.hard_gap_ms)) {
            a.drop_ms = fill_ms - target_;
            last_hard_ = now_ms;
            ++hard_drops_;
            ema_ = target_;
            if (active_) { active_ = false; active_ms_total_ += now_ms - t_active_; a.finished = true; }
            return a;
        }
        if (cfg_.catchup_ppm <= 0) return a;
        if (!active_ && ema_ > target_ + cfg_.start_ms) {
            active_ = true;
            t_active_ = now_ms;
            ++catchups_;
            a.started = true;
        } else if (active_ && ema_ <= target_ + cfg_.stop_ms) {
            active_ = false;
            active_ms_total_ += now_ms - t_active_;
            a.finished = true;
        }
        a.ppm = active_ ? cfg_.catchup_ppm : 0;
        return a;
    }

    bool learning() const { return learning_; }
    bool active() const { return active_; }
    double target() const { return target_; }
    double smoothed() const { return ema_; }
    uint32_t catchups() const { return catchups_; }
    uint32_t hardDrops() const { return hard_drops_; }
    uint64_t activeMsTotal() const { return active_ms_total_; }
    uint64_t activeSince() const { return t_active_; }

private:
    MediaCatchupConfig cfg_;
    bool started_, learning_, active_;
    uint64_t t_start_, t_last_, t_active_, last_hard_;
    double ema_, target_;
    uint32_t catchups_, hard_drops_;
    uint64_t active_ms_total_;
};

} // namespace nbt

#endif // AUDIO_MEDIA_CATCHUP_HPP
