#include "kinetic/telemetry.hpp"

#include <algorithm>

namespace kinetic {

void Telemetry::RofTracker::push(TimestampUs now_us) {
    stamps[head] = now_us;
    head = (head + 1U) % kRofWindowSize;
    if (count < kRofWindowSize) {
        ++count;
    }
}

uint16_t Telemetry::RofTracker::compute_bps_tenths(TimestampUs now_us) const {
    if (count < 2U) {
        return 0U;
    }
    // Collect stamps within the last 1.0 second
    TimestampUs oldest = 0ULL;
    TimestampUs newest = 0ULL;
    size_t recent = 0U;
    for (size_t i = 0; i < count; ++i) {
        const size_t idx = (head + kRofWindowSize - 1U - i) % kRofWindowSize;
        const TimestampUs t = stamps[idx];
        if (now_us >= t && (now_us - t <= 1000000ULL)) {
            if (recent == 0U) {
                newest = t;
            }
            oldest = t;
            ++recent;
        } else {
            break;
        }
    }
    if (recent < 2U || newest <= oldest) {
        return 0U;
    }
    const DurationUs span = newest - oldest;
    const uint64_t bps_tenths = ((static_cast<uint64_t>(recent - 1U)) * 10000000ULL) / span;
    if (bps_tenths > 999U) {
        return 999U;
    }
    return static_cast<uint16_t>(bps_tenths);
}

void Telemetry::reset(TimestampUs now_us, uint16_t game_timer_sec) {
    session_shots_ = 0U;
    session_pulls_ = 0U;
    has_shot_ = false;
    last_shot_us_ = now_us;
    last_activity_us_ = now_us;
    shot_rof_.reset();
    pull_rof_.reset();
    peak_shot_bps_tenths_ = 0U;
    peak_pull_bps_tenths_ = 0U;
    battery_min_mv_ = 4000U;
    last_battery_mv_ = 4000U;
    timer_running_ = false;
    timer_remaining_us_ = static_cast<DurationUs>(game_timer_sec) * 1000000ULL;
    timer_last_tick_us_ = now_us;
    fault_head_ = 0U;
    fault_count_ = 0U;
    last_fault_ = FaultCode::None;
}

void Telemetry::record_trigger_pull(TimestampUs now_us) {
    ++session_pulls_;
    last_activity_us_ = now_us;
    pull_rof_.push(now_us);
    const uint16_t live = pull_rof_.compute_bps_tenths(now_us);
    if (live > peak_pull_bps_tenths_) {
        peak_pull_bps_tenths_ = live;
    }
}

void Telemetry::record_shot_fired(TimestampUs now_us) {
    ++session_shots_;
    has_shot_ = true;
    last_shot_us_ = now_us;
    last_activity_us_ = now_us;
    shot_rof_.push(now_us);
    const uint16_t live = shot_rof_.compute_bps_tenths(now_us);
    if (live > peak_shot_bps_tenths_) {
        peak_shot_bps_tenths_ = live;
    }
}

void Telemetry::record_fault(TimestampUs now_us, FaultCode code) {
    if (code == FaultCode::None) {
        return;
    }
    last_fault_ = code;
    faults_[fault_head_] = FaultEntry{now_us, code};
    fault_head_ = (fault_head_ + 1U) % kFaultLogCapacity;
    if (fault_count_ < kFaultLogCapacity) {
        ++fault_count_;
    }
}

void Telemetry::update(TimestampUs now_us, uint16_t battery_mv) {
    last_battery_mv_ = battery_mv;
    if (battery_mv < battery_min_mv_) {
        battery_min_mv_ = battery_mv;
    }
    if (timer_running_ && now_us >= timer_last_tick_us_) {
        const DurationUs dt = now_us - timer_last_tick_us_;
        if (dt >= timer_remaining_us_) {
            timer_remaining_us_ = 0ULL;
            timer_running_ = false;
        } else {
            timer_remaining_us_ -= dt;
        }
    }
    timer_last_tick_us_ = now_us;
}

void Telemetry::start_game_timer(TimestampUs now_us) {
    timer_running_ = true;
    timer_last_tick_us_ = now_us;
}

void Telemetry::stop_game_timer(TimestampUs now_us) {
    update(now_us, last_battery_mv_);
    timer_running_ = false;
}

void Telemetry::reset_game_timer(uint16_t game_timer_sec) {
    timer_running_ = false;
    timer_remaining_us_ = static_cast<DurationUs>(game_timer_sec) * 1000000ULL;
}

void Telemetry::reset_session_stats() {
    session_shots_ = 0U;
    session_pulls_ = 0U;
    shot_rof_.reset();
    pull_rof_.reset();
    peak_shot_bps_tenths_ = 0U;
    peak_pull_bps_tenths_ = 0U;
}

uint16_t Telemetry::live_shot_bps_tenths(TimestampUs now_us) const {
    return shot_rof_.compute_bps_tenths(now_us);
}

uint16_t Telemetry::live_pull_bps_tenths(TimestampUs now_us) const {
    return pull_rof_.compute_bps_tenths(now_us);
}

uint16_t Telemetry::game_timer_remaining_sec(TimestampUs /*now_us*/) const {
    return static_cast<uint16_t>(timer_remaining_us_ / 1000000ULL);
}

DurationUs Telemetry::idle_duration_us(TimestampUs now_us) const {
    if (now_us < last_activity_us_) {
        return 0ULL;
    }
    return now_us - last_activity_us_;
}

const FaultEntry& Telemetry::fault_at(size_t logical_idx) const {
    static const FaultEntry kEmpty{};
    if (logical_idx >= fault_count_) {
        return kEmpty;
    }
    const size_t oldest = (fault_count_ < kFaultLogCapacity) ? 0U : fault_head_;
    return faults_[(oldest + logical_idx) % kFaultLogCapacity];
}

}  // namespace kinetic
