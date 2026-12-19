#include "kinetic/eye_controller.hpp"

namespace kinetic {

void EyeController::reset(const MarkerProfile& cfg) {
    manual_disabled_ = false;
    force_shot_pending_ = false;
    last_raw_blocked_ = false;
    last_signal_delta_ = 0;
    strike_count_ = 0U;
    in_fault_ = false;
    valid_clear_observed_ = true;
    stable_active_ = false;
    stable_since_us_ = 0ULL;
    state_entered_us_ = 0ULL;

    if (cfg.eye_mode == EyeMode::Off || cfg.eye_mode == EyeMode::Test) {
        cycle_state_ = CycleState::Idle;
    } else {
        cycle_state_ = CycleState::WaitingForBall;
    }
}

bool EyeController::evaluate_blocked(bool raw_digital_blocked,
                                     uint16_t adc_on,
                                     uint16_t adc_off,
                                     const MarkerProfile& cfg) {
    if (cfg.eye_hardware == EyeHardwareType::ReflectiveAnalog) {
        const int32_t delta = cfg.eye_ambient_cancel
                                  ? (static_cast<int32_t>(adc_on) - static_cast<int32_t>(adc_off))
                                  : static_cast<int32_t>(adc_on);
        last_signal_delta_ = delta;
        return delta >= static_cast<int32_t>(cfg.eye_adc_threshold);
    }
    last_signal_delta_ = raw_digital_blocked ? 4095 : 0;
    return raw_digital_blocked;
}

void EyeController::update(TimestampUs now_us,
                           bool raw_digital_blocked,
                           uint16_t adc_on,
                           uint16_t adc_off,
                           const MarkerProfile& cfg,
                           FaultCode& out_fault_event) {
    out_fault_event = FaultCode::None;
    const bool blocked = evaluate_blocked(raw_digital_blocked, adc_on, adc_off, cfg);
    last_raw_blocked_ = blocked;

    if (cfg.eye_mode == EyeMode::Off || manual_disabled_ || cfg.eye_mode == EyeMode::Test) {
        cycle_state_ = CycleState::Idle;
        stable_active_ = false;
        return;
    }

    if (cycle_state_ == CycleState::Idle) {
        cycle_state_ = CycleState::WaitingForBall;
        state_entered_us_ = now_us;
        stable_active_ = false;
    }

    const DurationUs empty_us = static_cast<DurationUs>(cfg.empty_time_tenths_ms) * 100ULL;
    const DurationUs bip_us = static_cast<DurationUs>(cfg.bip_delay_tenths_ms) * 100ULL;
    const DurationUs timeout_us = static_cast<DurationUs>(cfg.eye_timeout_ms) * 1000ULL;

    switch (cycle_state_) {
        case CycleState::Idle:
            break;

        case CycleState::PostShotWaitBoltClear: {
            if (!blocked) {
                if (!stable_active_) {
                    stable_active_ = true;
                    stable_since_us_ = now_us;
                }
                if (now_us - stable_since_us_ >= empty_us) {
                    valid_clear_observed_ = true;
                    cycle_state_ = CycleState::WaitingForBall;
                    state_entered_us_ = now_us;
                    stable_active_ = false;
                }
            } else {
                stable_active_ = false;
                if (now_us - state_entered_us_ >= timeout_us) {
                    // Beam stayed blocked post-shot (dirty eye / jammed bolt)
                    if (strike_count_ < 255U) {
                        ++strike_count_;
                    }
                    out_fault_event = FaultCode::EyeStuckBlocked;
                    if (cfg.eye_fault_strikes > 0U && strike_count_ >= cfg.eye_fault_strikes) {
                        in_fault_ = true;
                    }
                    cycle_state_ = CycleState::WaitingForBall;
                    state_entered_us_ = now_us;
                    stable_active_ = false;
                }
            }
            break;
        }

        case CycleState::WaitingForBall: {
            if (blocked) {
                if (!stable_active_) {
                    stable_active_ = true;
                    stable_since_us_ = now_us;
                }
                if (now_us - stable_since_us_ >= bip_us) {
                    cycle_state_ = CycleState::BallReady;
                    state_entered_us_ = now_us;
                    stable_active_ = false;
                    // Successful cycle clears progressive eye fault only if beam genuinely cleared first
                    if (valid_clear_observed_) {
                        strike_count_ = 0U;
                        in_fault_ = false;
                    }
                }
            } else {
                stable_active_ = false;
            }
            break;
        }

        case CycleState::BallReady: {
            // Rollback guard: if ball leaves breech (e.g., rolls back up feedneck) for >= EMPTY
            if (!blocked) {
                if (!stable_active_) {
                    stable_active_ = true;
                    stable_since_us_ = now_us;
                }
                if (now_us - stable_since_us_ >= empty_us) {
                    valid_clear_observed_ = true;
                    cycle_state_ = CycleState::WaitingForBall;
                    state_entered_us_ = now_us;
                    stable_active_ = false;
                }
            } else {
                stable_active_ = false;
            }
            break;
        }
    }
}

void EyeController::notify_shot_fired(TimestampUs now_us, const MarkerProfile& cfg) {
    force_shot_pending_ = false;
    if (cfg.eye_mode == EyeMode::Off || manual_disabled_ || cfg.eye_mode == EyeMode::Test) {
        return;
    }
    valid_clear_observed_ = false;
    cycle_state_ = CycleState::PostShotWaitBoltClear;
    state_entered_us_ = now_us;
    stable_active_ = false;
}

void EyeController::request_force_shot() {
    force_shot_pending_ = true;
}

void EyeController::toggle_manual_override(const MarkerProfile& cfg) {
    if (cfg.eye_mode != EyeMode::Normal) {
        return;
    }
    manual_disabled_ = !manual_disabled_;
    force_shot_pending_ = false;
    stable_active_ = false;
    if (!manual_disabled_) {
        cycle_state_ = CycleState::WaitingForBall;
    } else {
        cycle_state_ = CycleState::Idle;
    }
}

bool EyeController::is_ball_ready(const MarkerProfile& cfg) const {
    if (cfg.eye_mode == EyeMode::Off || manual_disabled_) {
        return true;
    }
    if (cfg.eye_mode == EyeMode::Test) {
        return false;
    }
    return cycle_state_ == CycleState::BallReady;
}

bool EyeController::can_fire(const MarkerProfile& cfg) const {
    if (cfg.eye_mode == EyeMode::Off || manual_disabled_ || in_fault_) {
        return true;
    }
    if (cfg.eye_mode == EyeMode::Test) {
        return false;
    }
    if (force_shot_pending_) {
        return true;
    }
    return cycle_state_ == CycleState::BallReady;
}

bool EyeController::consume_force_shot() {
    const bool was = force_shot_pending_;
    force_shot_pending_ = false;
    return was;
}

bool EyeController::tx_should_enable(const MarkerProfile& cfg) const {
    if (cfg.eye_mode == EyeMode::Off || manual_disabled_) {
        return false;
    }
    return true;
}

EyeHealth EyeController::health(const MarkerProfile& cfg) const {
    if (cfg.eye_mode == EyeMode::Off || manual_disabled_) {
        return EyeHealth::Disabled;
    }
    if (in_fault_) {
        return EyeHealth::Fault;
    }
    if (strike_count_ > 0U) {
        return EyeHealth::Warning;
    }
    return EyeHealth::Good;
}

}  // namespace kinetic
