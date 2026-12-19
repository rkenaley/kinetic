#include "kinetic/fire_mode.hpp"

#include <algorithm>

namespace kinetic {

void FireModeEngine::reset() {
    has_fired_ = false;
    last_shot_us_ = 0ULL;
    has_pull_ = false;
    last_pull_us_ = 0ULL;
    ramp_dropped_us_ = 0ULL;
    pulls_in_string_ = 0U;
    ramping_active_ = false;
    pending_shot_ = false;
    pending_shot_since_us_ = 0ULL;
    burst_remaining_ = 0U;
    auto_gate_open_ = false;
}

DurationUs FireModeEngine::min_shot_period_us(bool eye_healthy, const MarkerProfile& cfg) const {
    const uint16_t cap_tenths =
        eye_healthy ? cfg.rof_cap_eyes_on_tenths : cfg.rof_cap_eyes_off_tenths;
    DurationUs period = bps_tenths_to_period_us(cap_tenths);
    if (cfg.fire_mode == FireMode::Nxl) {
        if (period == 0ULL || period < kNxlLegalFloorUs) {
            period = kNxlLegalFloorUs;
        }
    }
    return period;
}

FireDecision FireModeEngine::update(TimestampUs now_us,
                                    TriggerEvent trig_event,
                                    bool trigger_held,
                                    bool eye_ready,
                                    bool eye_healthy,
                                    bool eyes_raw_blocked,
                                    bool sequencer_busy,
                                    const MarkerProfile& cfg,
                                    bool force_shot_request) {
    FireDecision decision{};

    // 1. Mech mode: telemetry only, zero solenoid output ever.
    if (cfg.fire_mode == FireMode::Mech) {
        ramping_active_ = false;
        pending_shot_ = false;
        burst_remaining_ = 0U;
        if (trig_event == TriggerEvent::PullEdge) {
            decision.mech_shot_counted = true;
        }
        return decision;
    }

    // 2. Sustain timeout check runs FIRST so ramping drops immediately with ZERO trailing shots.
    if (cfg.fire_mode == FireMode::Nxl || cfg.fire_mode == FireMode::Ramp) {
        const DurationUs sustain_window_us =
            (cfg.fire_mode == FireMode::Nxl)
                ? kNxlPullWindowUs
                : bps_tenths_to_period_us(cfg.ramp_sustain_bps_tenths);
        if (ramping_active_ && has_pull_ && (now_us - last_pull_us_ > sustain_window_us)) {
            ramping_active_ = false;
            ramp_dropped_us_ = now_us;
            pulls_in_string_ = 0U;
            pending_shot_ = false;
        }
    } else {
        ramping_active_ = false;
    }

    // 3. Process trigger edge events.
    if (trig_event == TriggerEvent::PullEdge) {
        switch (cfg.fire_mode) {
            case FireMode::Semi:
            case FireMode::DryFire:
            case FireMode::Response:
                pending_shot_ = true;
                pending_shot_since_us_ = now_us;
                break;

            case FireMode::Burst:
                burst_remaining_ = cfg.burst_count;
                pending_shot_ = true;
                pending_shot_since_us_ = now_us;
                break;

            case FireMode::Auto:
                auto_gate_open_ = true;
                pending_shot_ = true;
                pending_shot_since_us_ = now_us;
                break;

            case FireMode::Nxl:
            case FireMode::Ramp: {
                const DurationUs kick_in_window_us =
                    (cfg.fire_mode == FireMode::Nxl)
                        ? kNxlPullWindowUs
                        : bps_tenths_to_period_us(cfg.ramp_kick_in_bps_tenths);
                const uint8_t required_semi =
                    (cfg.fire_mode == FireMode::Nxl) ? kNxlKickInShots : cfg.ramp_kick_in_shots;

                const bool restart_allowed =
                    (cfg.fire_mode == FireMode::Ramp) &&
                    (cfg.ramp_restart_ms > 0U) &&
                    (ramp_dropped_us_ > 0ULL) &&
                    (now_us - ramp_dropped_us_ <= static_cast<DurationUs>(cfg.ramp_restart_ms) * 1000ULL);

                if (!ramping_active_ && restart_allowed) {
                    ramping_active_ = true;
                } else if (!ramping_active_) {
                    if (has_pull_ && (now_us - last_pull_us_ <= kick_in_window_us)) {
                        if (pulls_in_string_ < 255U) {
                            ++pulls_in_string_;
                        }
                    } else {
                        pulls_in_string_ = 1U;
                    }
                    if (pulls_in_string_ > required_semi) {
                        ramping_active_ = true;
                    }
                }

                pending_shot_ = true;
                pending_shot_since_us_ = now_us;
                break;
            }

            case FireMode::Mech:
                break;
        }

        last_pull_us_ = now_us;
        has_pull_ = true;
    } else if (trig_event == TriggerEvent::ReleaseEdge) {
        if (cfg.fire_mode == FireMode::Response) {
            pending_shot_ = true;
            pending_shot_since_us_ = now_us;
        } else if (cfg.fire_mode == FireMode::Auto) {
            auto_gate_open_ = false;
        }
    }

    if (cfg.fire_mode == FireMode::Auto && !trigger_held) {
        auto_gate_open_ = false;
    }

    if (force_shot_request) {
        pending_shot_ = true;
        pending_shot_since_us_ = now_us;
    }

    // 4. Dry-fire mode safety interlock: refuse to cycle if a paintball is detected.
    bool effective_eye_ready = eye_ready;
    if (cfg.fire_mode == FireMode::DryFire) {
        effective_eye_ready = !eyes_raw_blocked;
    }

    // Expire stale un-fired semi request so a ball dropping seconds later won't fire unexpectedly.
    if (pending_shot_ && !effective_eye_ready) {
        const DurationUs expire_us = static_cast<DurationUs>(cfg.eye_timeout_ms) * 1000ULL;
        if (now_us - pending_shot_since_us_ > expire_us) {
            pending_shot_ = false;
            burst_remaining_ = 0U;
        }
    }

    // 5. Evaluate ROF cap & sequencer availability.
    const DurationUs cap_period_us = min_shot_period_us(eye_healthy, cfg);
    const bool rof_ok = !has_fired_ || (cap_period_us == 0ULL) ||
                        (now_us - last_shot_us_ >= cap_period_us);

    if (sequencer_busy || !rof_ok || !effective_eye_ready) {
        return decision;
    }

    bool should_fire = false;
    if (ramping_active_) {
        should_fire = true;
        pending_shot_ = false;
    } else if (cfg.fire_mode == FireMode::Auto && auto_gate_open_ && trigger_held) {
        should_fire = true;
        pending_shot_ = false;
    } else if (pending_shot_) {
        should_fire = true;
        pending_shot_ = false;
        if (cfg.fire_mode == FireMode::Burst && burst_remaining_ > 1U) {
            --burst_remaining_;
            pending_shot_ = true;
            pending_shot_since_us_ = now_us;
        } else {
            burst_remaining_ = 0U;
        }
    }

    if (should_fire) {
        decision.request_shot = true;
        decision.clear_force_shot = true;
        last_shot_us_ = now_us;
        has_fired_ = true;
    }

    return decision;
}

}  // namespace kinetic
