#include "kinetic/board_engine.hpp"

#include <cstring>

namespace kinetic {

void BoardEngine::init(TimestampUs now_us) {
    last_tourney_lock_ = false;
    brownout_active_ = false;
    config_dirty_ = false;
    last_power_btn_ = false;
    power_btn_down_us_ = 0ULL;
    eye_toggle_latched_ = false;
    force_shot_used_this_pull_ = false;

    const MarkerProfile cfg = config_.effective_profile(false);
    trigger_.reset();
    eyes_.reset(cfg);
    fire_mode_.reset();
    sequencer_.reset();
    telemetry_.reset(now_us, cfg.game_timer_sec);
}

void BoardEngine::compute_led(TimestampUs /*now_us*/,
                              const MarkerProfile& cfg,
                              HardwareOutputs& out) const {
    if (brownout_active_) {
        out.led_r = 255U;
        out.led_g = 0U;
        out.led_b = 0U;
        out.led_pattern = LedPattern::FastBlink;
        return;
    }
    if (cfg.fire_mode == FireMode::Mech) {
        out.led_r = 0U;
        out.led_g = 128U;
        out.led_b = 255U;
        out.led_pattern = LedPattern::Solid;
        return;
    }
    if (cfg.eye_mode == EyeMode::Test) {
        if (eyes_.is_raw_blocked()) {
            out.led_r = 0U;
            out.led_g = 255U;
            out.led_b = 0U;
        } else {
            out.led_r = 255U;
            out.led_g = 0U;
            out.led_b = 0U;
        }
        out.led_pattern = LedPattern::Solid;
        return;
    }

    const EyeHealth h = eyes_.health(cfg);
    switch (h) {
        case EyeHealth::Disabled:
            out.led_r = 255U;
            out.led_g = 160U;
            out.led_b = 0U;
            out.led_pattern = LedPattern::FastBlink;
            break;
        case EyeHealth::Fault:
            out.led_r = 160U;
            out.led_g = 0U;
            out.led_b = 255U;
            out.led_pattern = LedPattern::Solid;
            break;
        case EyeHealth::Warning:
            out.led_r = 255U;
            out.led_g = 200U;
            out.led_b = 0U;
            out.led_pattern = LedPattern::SlowBlink;
            break;
        case EyeHealth::Good:
        default:
            if (eyes_.is_ball_ready(cfg)) {
                out.led_r = 0U;
                out.led_g = 255U;
                out.led_b = 0U;
                out.led_pattern = LedPattern::Solid;
            } else {
                out.led_r = 255U;
                out.led_g = 0U;
                out.led_b = 0U;
                out.led_pattern = LedPattern::SlowBlink;
            }
            break;
    }
}

HardwareOutputs BoardEngine::tick(TimestampUs now_us, const HardwareInputs& in) {
    HardwareOutputs out{};
    last_tourney_lock_ = in.tourney_lock;
    const MarkerProfile cfg = config_.effective_profile(in.tourney_lock);

    telemetry_.update(now_us, in.battery_mv);

    // Power button tracks long press (> 3s -> sleep request)
    if (in.power_button && !last_power_btn_) {
        power_btn_down_us_ = now_us;
    } else if (in.power_button && (now_us - power_btn_down_us_ >= 3000000ULL)) {
        out.sleep_requested = true;
    }
    last_power_btn_ = in.power_button;

    if (cfg.sleep_timeout_min > 0U) {
        const DurationUs sleep_us = static_cast<DurationUs>(cfg.sleep_timeout_min) * 60000000ULL;
        if (telemetry_.idle_duration_us(now_us) >= sleep_us && !sequencer_.is_busy()) {
            out.sleep_requested = true;
        }
    }

    // Brownout protection: force solenoid off if voltage drops below threshold
    if (in.battery_mv < cfg.low_battery_mv) {
        if (!brownout_active_) {
            brownout_active_ = true;
            telemetry_.record_fault(now_us, FaultCode::Brownout);
        }
        sequencer_.force_off();
        compute_led(now_us, cfg, out);
        return out;
    }
    brownout_active_ = false;

    // Update sequencer first so a finishing dwell clears busy state
    sequencer_.update(now_us, cfg);

    // Trigger filtering
    const TriggerEvent trig_evt =
        trigger_.update(now_us, in.trigger_raw, in.trigger_adc, cfg);
    if (trig_evt == TriggerEvent::PullEdge) {
        telemetry_.record_trigger_pull(now_us);
        eye_toggle_latched_ = false;
        force_shot_used_this_pull_ = false;
    } else if (trig_evt == TriggerEvent::ReleaseEdge) {
        eye_toggle_latched_ = false;
        force_shot_used_this_pull_ = false;
    }

    // Update eyes
    FaultCode eye_fault = FaultCode::None;
    eyes_.update(now_us, in.eye_ball_raw, in.eye_adc_on, in.eye_adc_off, cfg, eye_fault);
    if (eye_fault != FaultCode::None) {
        telemetry_.record_fault(now_us, eye_fault);
    }

    // Trigger hold shortcuts (Force Shot & Eye Toggle) when not in Mech/Test
    bool force_shot_now = false;
    if (trigger_.is_pulled() && cfg.fire_mode != FireMode::Mech && cfg.eye_mode != EyeMode::Test) {
        const DurationUs held_us = trigger_.hold_duration_us(now_us);

        // Long hold toggles eyes in EyeMode::Normal
        if (cfg.eye_mode == EyeMode::Normal &&
            cfg.eye_toggle_hold_ms > 0U &&
            !eye_toggle_latched_ &&
            held_us >= static_cast<DurationUs>(cfg.eye_toggle_hold_ms) * 1000ULL) {
            eyes_.toggle_manual_override(cfg);
            eye_toggle_latched_ = true;
        } else if (cfg.force_shot_hold_ms > 0U &&
                   !force_shot_used_this_pull_ &&
                   !eyes_.is_ball_ready(cfg) &&
                   held_us >= static_cast<DurationUs>(cfg.force_shot_hold_ms) * 1000ULL &&
                   trig_evt != TriggerEvent::PullEdge) {
            // Request force shot once per pull if eyes are blocking
            if (cfg.eye_mode == EyeMode::AlwaysOn ||
                (cfg.eye_mode == EyeMode::Normal && !eye_toggle_latched_)) {
                eyes_.request_force_shot();
                force_shot_used_this_pull_ = true;
                force_shot_now = true;
            }
        }
    }

    // Fire mode decision
    const EyeHealth eye_health = eyes_.health(cfg);
    const bool eye_healthy = (eye_health == EyeHealth::Good || eye_health == EyeHealth::Warning);
    const FireDecision decision = fire_mode_.update(
        now_us,
        trig_evt,
        trigger_.is_pulled(),
        eyes_.can_fire(cfg),
        eye_healthy,
        eyes_.is_raw_blocked(),
        sequencer_.is_busy(),
        cfg,
        force_shot_now);

    if (decision.mech_shot_counted) {
        telemetry_.record_shot_fired(now_us);
        config_.increment_lifetime_shots();
        config_dirty_ = true;
    }

    if (decision.request_shot) {
        const DurationUs idle_us =
            telemetry_.has_fired_before()
                ? (now_us - telemetry_.last_shot_us())
                : 0ULL;
        bool dwell_clamped = false;
        if (sequencer_.start_shot(now_us, idle_us, telemetry_.has_fired_before(), cfg, dwell_clamped)) {
            if (dwell_clamped) {
                telemetry_.record_fault(now_us, FaultCode::DwellClamped);
            }
            if (decision.clear_force_shot) {
                eyes_.consume_force_shot();
            }
            eyes_.notify_shot_fired(now_us, cfg);
            trigger_.notify_shot_fired(now_us, sequencer_.last_dwell_us(), cfg);
            telemetry_.record_shot_fired(now_us);
            config_.increment_lifetime_shots();
            config_dirty_ = true;
        }
    }

    out.solenoid_active = sequencer_.solenoid_active();
    out.solenoid_pwm_pct = sequencer_.solenoid_pwm_pct();
    out.solenoid_remaining_us = sequencer_.remaining_dwell_us(now_us);
    out.eye_tx_enable = eyes_.tx_should_enable(cfg);
    compute_led(now_us, cfg, out);
    return out;
}

size_t BoardEngine::handle_command(TimestampUs now_us,
                                   const char* cmd_line,
                                   char* out_buf,
                                   size_t out_cap) {
    const MarkerProfile cfg = config_.effective_profile(last_tourney_lock_);
    ProtocolContext ctx{
        config_,
        telemetry_,
        eyes_,
        last_tourney_lock_,
        trigger_.is_pulled(),
        fire_mode_.is_ramping(),
        now_us,
        config_dirty_,
    };
    const uint8_t prev_profile = config_.active_profile_index();
    const size_t n = process_command_line(cmd_line, ctx, out_buf, out_cap);
    config_dirty_ = ctx.config_dirty;
    if (n >= 2U && std::strncmp(out_buf, "OK", 2) == 0) {
        const bool reset_cmd =
            (cmd_line != nullptr && std::strstr(cmd_line, "RESET DEFAULTS") != nullptr);
        if (reset_cmd || config_.active_profile_index() != prev_profile) {
            fire_mode_.reset();
            eyes_.reset(config_.effective_profile(last_tourney_lock_));
        }
    }
    (void)cfg;
    return n;
}

bool BoardEngine::consume_config_dirty() {
    const bool dirty = config_dirty_;
    config_dirty_ = false;
    return dirty;
}

}  // namespace kinetic
