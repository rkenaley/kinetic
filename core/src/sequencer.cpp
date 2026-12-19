#include "kinetic/sequencer.hpp"

#include <algorithm>

namespace kinetic {

void PneumaticSequencer::reset() {
    state_ = State::Idle;
    phase_start_us_ = 0ULL;
    loader_delay_us_ = 0ULL;
    active_dwell_us_ = 0ULL;
    peak_time_us_ = 0ULL;
    hold_duty_pct_ = 100U;
    current_pwm_pct_ = 0U;
    peak_hold_enabled_ = false;
    last_used_fsdo_ = false;
}

bool PneumaticSequencer::start_shot(TimestampUs now_us,
                                    DurationUs idle_duration_us,
                                    bool has_fired_before,
                                    const MarkerProfile& cfg,
                                    bool& out_dwell_clamped) {
    out_dwell_clamped = false;
    if (state_ != State::Idle) {
        return false;
    }

    DurationUs dwell_us = static_cast<DurationUs>(cfg.dwell_tenths_ms) * 100ULL;

    // FSDO / Anti-Bolt-Stick compensation on first shot or after idle >= fsdo_idle_sec
    const DurationUs fsdo_idle_us = static_cast<DurationUs>(cfg.fsdo_idle_sec) * 1000000ULL;
    const bool apply_fsdo =
        (cfg.fsdo_dwell_tenths_ms > 0U) && (!has_fired_before || idle_duration_us >= fsdo_idle_us);
    last_used_fsdo_ = apply_fsdo;
    if (apply_fsdo) {
        dwell_us += static_cast<DurationUs>(cfg.fsdo_dwell_tenths_ms) * 100ULL;
    }

    if (dwell_us > kMaxSafeDwellUs) {
        dwell_us = kMaxSafeDwellUs;
        out_dwell_clamped = true;
    }

    active_dwell_us_ = dwell_us;
    loader_delay_us_ = static_cast<DurationUs>(cfg.loader_delay_tenths_ms) * 100ULL;
    peak_hold_enabled_ = cfg.peak_hold_enable;
    peak_time_us_ = static_cast<DurationUs>(cfg.peak_time_tenths_ms) * 100ULL;
    hold_duty_pct_ = std::clamp<uint8_t>(cfg.hold_duty_pct, 20U, 100U);

    phase_start_us_ = now_us;
    if (loader_delay_us_ > 0ULL) {
        state_ = State::LoaderDelay;
        current_pwm_pct_ = 0U;
    } else {
        state_ = State::Dwelling;
        current_pwm_pct_ = 100U;
    }
    return true;
}

void PneumaticSequencer::update(TimestampUs now_us, const MarkerProfile& /*cfg*/) {
    if (state_ == State::Idle) {
        current_pwm_pct_ = 0U;
        return;
    }

    if (state_ == State::LoaderDelay) {
        if (now_us - phase_start_us_ >= loader_delay_us_) {
            state_ = State::Dwelling;
            phase_start_us_ = now_us;
            current_pwm_pct_ = 100U;
        }
        return;
    }

    // State::Dwelling
    const DurationUs elapsed = now_us - phase_start_us_;
    if (elapsed >= active_dwell_us_) {
        state_ = State::Idle;
        current_pwm_pct_ = 0U;
        return;
    }

    if (peak_hold_enabled_ && elapsed >= peak_time_us_) {
        current_pwm_pct_ = hold_duty_pct_;
    } else {
        current_pwm_pct_ = 100U;
    }
}

void PneumaticSequencer::force_off() {
    state_ = State::Idle;
    current_pwm_pct_ = 0U;
}

DurationUs PneumaticSequencer::remaining_dwell_us(TimestampUs now_us) const {
    if (state_ != State::Dwelling) {
        return 0ULL;
    }
    const DurationUs elapsed = now_us - phase_start_us_;
    if (elapsed >= active_dwell_us_) {
        return 0ULL;
    }
    return active_dwell_us_ - elapsed;
}

}  // namespace kinetic
