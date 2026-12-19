#include "kinetic/trigger_filter.hpp"

namespace kinetic {

void TriggerFilter::reset() {
    state_ = State::Released;
    initialized_ = false;
    debounced_pulled_ = false;
    hall_schmitt_state_ = false;
    candidate_start_us_ = 0ULL;
    lockout_until_us_ = 0ULL;
    inhibit_until_us_ = 0ULL;
    has_pulled_ = false;
    has_prev_pull_ = false;
    last_pull_us_ = 0ULL;
    prev_pull_us_ = 0ULL;
    last_release_us_ = 0ULL;
}

bool TriggerFilter::read_normalized_raw(bool raw_digital,
                                        uint16_t raw_adc,
                                        const MarkerProfile& cfg) {
    if (cfg.trigger_type == TriggerInputType::HallAnalog) {
        if (!hall_schmitt_state_) {
            if (raw_adc >= cfg.hall_pull_threshold) {
                hall_schmitt_state_ = true;
            }
        } else {
            if (raw_adc <= cfg.hall_release_threshold) {
                hall_schmitt_state_ = false;
            }
        }
        return hall_schmitt_state_;
    }
    return raw_digital;
}

TriggerEvent TriggerFilter::update(TimestampUs now_us,
                                   bool raw_digital,
                                   uint16_t raw_adc,
                                   const MarkerProfile& cfg) {
    const bool raw_pulled = read_normalized_raw(raw_digital, raw_adc, cfg);

    if (!initialized_) {
        initialized_ = true;
        debounced_pulled_ = raw_pulled;
        state_ = raw_pulled ? State::Pulled : State::Released;
        if (raw_pulled) {
            last_pull_us_ = now_us;
        } else {
            last_release_us_ = now_us;
        }
        return TriggerEvent::None;
    }

    const DurationUs pull_time_us = static_cast<DurationUs>(cfg.pull_time_tenths_ms) * 100ULL;
    const DurationUs base_rel_us = static_cast<DurationUs>(cfg.release_time_tenths_ms) * 100ULL;
    const DurationUs debounce_us = static_cast<DurationUs>(cfg.debounce_tenths_ms) * 100ULL;
    const DurationUs slow_extra_us = static_cast<DurationUs>(cfg.slow_pull_extra_tenths_ms) * 100ULL;

    switch (state_) {
        case State::Released: {
            if (raw_pulled && now_us >= lockout_until_us_ && now_us >= inhibit_until_us_) {
                state_ = State::DebouncingPull;
                candidate_start_us_ = now_us;
            }
            break;
        }

        case State::DebouncingPull: {
            if (!raw_pulled || now_us < inhibit_until_us_) {
                state_ = State::Released;
                break;
            }
            if (now_us - candidate_start_us_ >= pull_time_us) {
                state_ = State::Pulled;
                debounced_pulled_ = true;
                if (has_pulled_) {
                    prev_pull_us_ = last_pull_us_;
                    has_prev_pull_ = true;
                }
                last_pull_us_ = now_us;
                has_pulled_ = true;
                lockout_until_us_ = now_us + debounce_us;
                return TriggerEvent::PullEdge;
            }
            break;
        }

        case State::Pulled: {
            if (!raw_pulled && now_us >= lockout_until_us_) {
                state_ = State::DebouncingRelease;
                candidate_start_us_ = now_us;
            }
            break;
        }

        case State::DebouncingRelease: {
            if (raw_pulled) {
                state_ = State::Pulled;
                break;
            }
            // rMod-style adaptive slow-pull margin: slow trigger cadence (<4 BPS, >250ms)
            // gets extra release stabilization without slowing down fast tournament walking.
            const bool is_slow_cadence =
                !has_prev_pull_ ||
                (last_pull_us_ - prev_pull_us_ > 250000ULL) ||
                (now_us - last_pull_us_ > 250000ULL);
            const DurationUs req_rel_us =
                base_rel_us + (is_slow_cadence ? slow_extra_us : 0ULL);

            if (now_us - candidate_start_us_ >= req_rel_us) {
                state_ = State::Released;
                debounced_pulled_ = false;
                last_release_us_ = now_us;
                lockout_until_us_ = now_us + debounce_us;
                return TriggerEvent::ReleaseEdge;
            }
            break;
        }
    }

    return TriggerEvent::None;
}

void TriggerFilter::notify_shot_fired(TimestampUs now_us,
                                      DurationUs dwell_us,
                                      const MarkerProfile& cfg) {
    if (cfg.cycle_inhibit_ms == 0U) {
        return;
    }
    const TimestampUs until =
        now_us + dwell_us + static_cast<DurationUs>(cfg.cycle_inhibit_ms) * 1000ULL;
    if (until > inhibit_until_us_) {
        inhibit_until_us_ = until;
    }
}

bool TriggerFilter::is_inhibited(TimestampUs now_us) const {
    return now_us < inhibit_until_us_;
}

DurationUs TriggerFilter::hold_duration_us(TimestampUs now_us) const {
    if (!debounced_pulled_ || now_us < last_pull_us_) {
        return 0ULL;
    }
    return now_us - last_pull_us_;
}

}  // namespace kinetic
