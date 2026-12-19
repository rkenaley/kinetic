#pragma once

#include <cstdint>

#include "kinetic/config.hpp"
#include "kinetic/types.hpp"

namespace kinetic {

class PneumaticSequencer {
public:
    void reset();

    /// Starts a single-solenoid open-bolt firing cycle.
    /// Returns true if the cycle started; `out_dwell_clamped` is set if dwell exceeded kMaxSafeDwellUs.
    bool start_shot(TimestampUs now_us,
                    DurationUs idle_duration_us,
                    bool has_fired_before,
                    const MarkerProfile& cfg,
                    bool& out_dwell_clamped);

    /// Updates active loader delay / dwell / peak-and-hold PWM timing.
    void update(TimestampUs now_us, const MarkerProfile& cfg);

    /// Immediately forces solenoid off (safety / brownout / reset).
    void force_off();

    bool is_busy() const { return state_ != State::Idle; }
    bool solenoid_active() const { return state_ == State::Dwelling; }
    uint8_t solenoid_pwm_pct() const { return current_pwm_pct_; }
    DurationUs remaining_dwell_us(TimestampUs now_us) const;
    DurationUs last_dwell_us() const { return active_dwell_us_; }
    bool last_shot_used_fsdo() const { return last_used_fsdo_; }

private:
    enum class State : uint8_t {
        Idle = 0,
        LoaderDelay = 1,
        Dwelling = 2
    };

    State state_ = State::Idle;
    TimestampUs phase_start_us_ = 0ULL;
    DurationUs loader_delay_us_ = 0ULL;
    DurationUs active_dwell_us_ = 0ULL;
    DurationUs peak_time_us_ = 0ULL;
    uint8_t hold_duty_pct_ = 100U;
    uint8_t current_pwm_pct_ = 0U;
    bool peak_hold_enabled_ = false;
    bool last_used_fsdo_ = false;
};

}  // namespace kinetic
