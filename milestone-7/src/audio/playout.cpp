// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "audio/playout.hpp"

namespace nbt {

StreamWatch::StreamWatch() : pulls_(0), short_(0), empty_(0), min_queued_(0), total_gaps_(0) {}

void StreamWatch::resetInterval() {
    pulls_ = short_ = empty_ = 0;
    min_queued_ = 0;
}

void StreamWatch::resetAll() {
    resetInterval();
    total_gaps_ = 0;
}

void StreamWatch::onPull(bool started, size_t queued, size_t got, size_t need) {
    if (!started) return;
    if (pulls_ == 0 || queued < min_queued_) min_queued_ = queued;
    ++pulls_;
    if (got == 0) { ++empty_; ++total_gaps_; }
    else if (got < need) { ++short_; ++total_gaps_; }
}

size_t estimateOutFrames(size_t ring_bytes, size_t pending_samples, uint32_t src_rate, uint32_t src_ch,
                         uint32_t out_rate, uint32_t out_ch) {
    const size_t pending = out_ch ? pending_samples / out_ch : 0;
    if (!src_rate || !src_ch) return pending;
    const uint64_t in_frames = ring_bytes / ((size_t)src_ch * 2u);
    return pending + (size_t)(in_frames * out_rate / src_rate);
}

UnderrunGuard::UnderrunGuard(uint32_t budget_ms) : budget_ms_(budget_ms), starved_(false), timeouts_(0) {}

void UnderrunGuard::reset() {
    starved_ = false;
    timeouts_ = 0;
}

bool UnderrunGuard::shouldWait(bool started, size_t avail_frames, size_t need_frames, uint32_t waited_ms,
                               bool can_wait) {
    if (!budget_ms_ || !started) return false;
    if (avail_frames >= need_frames) { starved_ = false; return false; }
    if (starved_ || !can_wait) return false;
    if (waited_ms >= budget_ms_) { starved_ = true; ++timeouts_; return false; }
    return true;
}

void UnderrunGuard::onPulled(bool started, size_t got_frames, size_t need_frames) {
    if (started && got_frames >= need_frames) starved_ = false;
}

bool waitIsSafe(bool last_write_blocked, int64_t lead_ms, uint32_t budget_ms, uint32_t block_ms) {
    if (last_write_blocked) return true;
    return lead_ms >= (int64_t)budget_ms + (int64_t)block_ms + 20;
}

PrerollGate::PrerollGate()
    : target_(0), start_target_(0), cur_target_(0), stall_floor_(0), hold_ms_(0), start_hold_ms_(0), cur_hold_ms_(0),
      stall_ms_(0), longest_gap_ms_(0), open_(true), start_hold_(false), since_ms_(0), last_avail_(0), grew_ms_(0), holds_(0), total_holds_(0),
      have_start_(false) {
    last_start_.frames = 0; last_start_.held_ms = 0; last_start_.why = 0; last_start_.longest_gap_ms = 0;
}

void PrerollGate::configure(size_t target_frames, uint32_t hold_ms) {
    target_ = target_frames;
    hold_ms_ = hold_ms;
    start_target_ = 0;
    start_hold_ms_ = 0;
    stall_ms_ = 0;
    restart();
}

void PrerollGate::setStartCushion(size_t start_frames, uint32_t start_hold_ms, uint32_t stall_ms) {
    start_target_ = start_frames;
    start_hold_ms_ = start_hold_ms;
    stall_ms_ = stall_ms;
    restart();
}

void PrerollGate::restart() {
    start_hold_ = start_target_ > target_;
    cur_target_ = start_hold_ ? start_target_ : target_;
    cur_hold_ms_ = start_hold_ ? start_hold_ms_ : hold_ms_;
    open_ = (cur_target_ == 0);
    since_ms_ = 0;
    last_avail_ = 0;
    grew_ms_ = 0;
    longest_gap_ms_ = 0;
}

void PrerollGate::reset() {
    restart();
    holds_ = 0;
    total_holds_ = 0;
    have_start_ = false;
}

bool PrerollGate::ready(bool started, size_t avail_frames, uint64_t now_ms) {
    if (!started) {               // stopped: its tail plays out, and the next START holds it again
        restart();
        return true;
    }
    if (open_) return true;
    if (avail_frames == 0) { since_ms_ = 0; last_avail_ = 0; longest_gap_ms_ = 0; return false; }
    if (since_ms_ == 0) { since_ms_ = now_ms ? now_ms : 1; grew_ms_ = since_ms_; last_avail_ = avail_frames; }
    if (avail_frames > last_avail_) { last_avail_ = avail_frames; grew_ms_ = now_ms; }
    const uint64_t gap = now_ms - grew_ms_;   // since the queue last grew
    if (gap > longest_gap_ms_) longest_gap_ms_ = (uint32_t)gap;
    int why = -1;
    if (avail_frames >= cur_target_) why = 0;
    else if (now_ms - since_ms_ >= (uint64_t)cur_hold_ms_) why = 1;
    else if (start_hold_ && stall_ms_ && stall_floor_ && avail_frames >= stall_floor_ && gap >= (uint64_t)stall_ms_)
        why = 2;
    if (why < 0) return false;
    if (start_hold_) {
        last_start_.frames = avail_frames;
        last_start_.held_ms = (uint32_t)(now_ms - since_ms_);
        last_start_.why = why;
        last_start_.longest_gap_ms = longest_gap_ms_;
        have_start_ = true;
    }
    open_ = true;
    start_hold_ = false;
    since_ms_ = 0;
    ++holds_;
    ++total_holds_;
    return true;
}

void PrerollGate::onPulled(bool started, size_t got_frames) {
    if (started && open_ && target_ && got_frames == 0) {   // ran empty: hold again, for the normal target only
        open_ = false;
        start_hold_ = false;
        cur_target_ = target_;
        cur_hold_ms_ = hold_ms_;
        since_ms_ = 0;
        last_avail_ = 0;
    }
}

bool PrerollGate::takeStartHold(StartHold* out) {
    if (!have_start_) return false;
    have_start_ = false;
    if (out) *out = last_start_;
    return true;
}

} // namespace nbt
