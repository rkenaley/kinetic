#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "kinetic/types.hpp"

namespace kinetic {

constexpr size_t kFaultLogCapacity = 8U;
constexpr size_t kRofWindowSize = 8U;

struct FaultEntry {
    TimestampUs timestamp_us = 0ULL;
    FaultCode code = FaultCode::None;
};

class Telemetry {
public:
    void reset(TimestampUs now_us, uint16_t game_timer_sec);

    void record_trigger_pull(TimestampUs now_us);
    void record_shot_fired(TimestampUs now_us);
    void record_fault(TimestampUs now_us, FaultCode code);
    void update(TimestampUs now_us, uint16_t battery_mv);

    void start_game_timer(TimestampUs now_us);
    void stop_game_timer(TimestampUs now_us);
    void reset_game_timer(uint16_t game_timer_sec);
    void reset_session_stats();

    uint32_t session_shots() const { return session_shots_; }
    uint32_t session_pulls() const { return session_pulls_; }
    uint16_t live_shot_bps_tenths(TimestampUs now_us) const;
    uint16_t peak_shot_bps_tenths() const { return peak_shot_bps_tenths_; }
    uint16_t live_pull_bps_tenths(TimestampUs now_us) const;
    uint16_t peak_pull_bps_tenths() const { return peak_pull_bps_tenths_; }

    uint16_t game_timer_remaining_sec(TimestampUs now_us) const;
    bool game_timer_running() const { return timer_running_; }
    uint16_t last_battery_mv() const { return last_battery_mv_; }

    DurationUs idle_duration_us(TimestampUs now_us) const;
    bool has_fired_before() const { return has_shot_; }
    TimestampUs last_shot_us() const { return last_shot_us_; }

    FaultCode last_fault() const { return last_fault_; }
    size_t fault_count() const { return fault_count_; }
    const FaultEntry& fault_at(size_t logical_idx) const;

private:
    struct RofTracker {
        std::array<TimestampUs, kRofWindowSize> stamps{};
        size_t head = 0U;
        size_t count = 0U;

        void reset() {
            head = 0U;
            count = 0U;
        }
        void push(TimestampUs now_us);
        uint16_t compute_bps_tenths(TimestampUs now_us) const;
    };

    uint32_t session_shots_ = 0U;
    uint32_t session_pulls_ = 0U;
    bool has_shot_ = false;
    TimestampUs last_shot_us_ = 0ULL;
    TimestampUs last_activity_us_ = 0ULL;

    RofTracker shot_rof_{};
    RofTracker pull_rof_{};
    uint16_t peak_shot_bps_tenths_ = 0U;
    uint16_t peak_pull_bps_tenths_ = 0U;

    uint16_t battery_min_mv_ = 0U;
    uint16_t last_battery_mv_ = 4000U;

    bool timer_running_ = false;
    DurationUs timer_remaining_us_ = 0ULL;
    TimestampUs timer_last_tick_us_ = 0ULL;

    std::array<FaultEntry, kFaultLogCapacity> faults_{};
    size_t fault_head_ = 0U;
    size_t fault_count_ = 0U;
    FaultCode last_fault_ = FaultCode::None;
};

}  // namespace kinetic
