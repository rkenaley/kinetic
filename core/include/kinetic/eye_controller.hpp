#pragma once

#include <cstdint>

#include "kinetic/config.hpp"
#include "kinetic/types.hpp"

namespace kinetic {

class EyeController {
public:
    enum class CycleState : uint8_t {
        Idle = 0,
        PostShotWaitBoltClear = 1,  // Looking for clear beam >= EMPTY time
        WaitingForBall = 2,         // Breech empty, looking for ball >= BIP time
        BallReady = 3               // Paintball confirmed seated in breech
    };

    void reset(const MarkerProfile& cfg);

    /// Updates eye state machine. Sets `out_fault_event` if a new Fault/Timeout transition occurs.
    void update(TimestampUs now_us,
                bool raw_digital_blocked,
                uint16_t adc_on,
                uint16_t adc_off,
                const MarkerProfile& cfg,
                FaultCode& out_fault_event);

    /// Called when the firing solenoid opens the cycle so eyes verify bolt travel & ball drop.
    void notify_shot_fired(TimestampUs now_us, const MarkerProfile& cfg);

    /// Requests a single forced shot when breech is empty.
    void request_force_shot();

    /// Toggles runtime manual override (eyes disabled until toggled back or reboot).
    void toggle_manual_override(const MarkerProfile& cfg);

    bool is_ball_ready(const MarkerProfile& cfg) const;
    bool can_fire(const MarkerProfile& cfg) const;
    bool consume_force_shot();
    bool is_manually_disabled() const { return manual_disabled_; }
    bool is_raw_blocked() const { return last_raw_blocked_; }
    int32_t last_signal_delta() const { return last_signal_delta_; }
    bool tx_should_enable(const MarkerProfile& cfg) const;

    CycleState cycle_state() const { return cycle_state_; }
    EyeHealth health(const MarkerProfile& cfg) const;
    uint8_t strike_count() const { return strike_count_; }

private:
    bool evaluate_blocked(bool raw_digital_blocked,
                          uint16_t adc_on,
                          uint16_t adc_off,
                          const MarkerProfile& cfg);

    CycleState cycle_state_ = CycleState::WaitingForBall;
    bool manual_disabled_ = false;
    bool force_shot_pending_ = false;
    bool last_raw_blocked_ = false;
    int32_t last_signal_delta_ = 0;

    uint8_t strike_count_ = 0U;
    bool in_fault_ = false;
    bool valid_clear_observed_ = true;

    TimestampUs state_entered_us_ = 0ULL;
    TimestampUs stable_since_us_ = 0ULL;
    bool stable_active_ = false;
};

}  // namespace kinetic
