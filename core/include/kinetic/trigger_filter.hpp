#pragma once

#include <cstdint>

#include "kinetic/config.hpp"
#include "kinetic/types.hpp"

namespace kinetic {

enum class TriggerEvent : uint8_t {
    None = 0,
    PullEdge = 1,
    ReleaseEdge = 2
};

class TriggerFilter {
public:
    void reset();

    /// Processes raw trigger state at `now_us`. Returns PullEdge or ReleaseEdge on clean transitions.
    TriggerEvent update(TimestampUs now_us,
                        bool raw_digital,
                        uint16_t raw_adc,
                        const MarkerProfile& cfg);

    /// Arms post-shot recoil/kick blanking (`cycle_inhibit_ms`) from shot start (`now_us + dwell_us`).
    void notify_shot_fired(TimestampUs now_us, DurationUs dwell_us, const MarkerProfile& cfg);

    bool is_pulled() const { return debounced_pulled_; }
    bool is_inhibited(TimestampUs now_us) const;

    DurationUs hold_duration_us(TimestampUs now_us) const;
    TimestampUs last_pull_us() const { return last_pull_us_; }
    TimestampUs prev_pull_us() const { return prev_pull_us_; }
    bool has_pulled_before() const { return has_pulled_; }

private:
    enum class State : uint8_t {
        Released = 0,
        DebouncingPull = 1,
        Pulled = 2,
        DebouncingRelease = 3
    };

    bool read_normalized_raw(bool raw_digital, uint16_t raw_adc, const MarkerProfile& cfg);

    State state_ = State::Released;
    bool initialized_ = false;
    bool debounced_pulled_ = false;
    bool hall_schmitt_state_ = false;

    TimestampUs candidate_start_us_ = 0ULL;
    TimestampUs lockout_until_us_ = 0ULL;
    TimestampUs inhibit_until_us_ = 0ULL;

    bool has_pulled_ = false;
    bool has_prev_pull_ = false;
    TimestampUs last_pull_us_ = 0ULL;
    TimestampUs prev_pull_us_ = 0ULL;
    TimestampUs last_release_us_ = 0ULL;
};

}  // namespace kinetic
