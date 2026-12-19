#pragma once

#include <cstdint>

#include "kinetic/config.hpp"
#include "kinetic/trigger_filter.hpp"
#include "kinetic/types.hpp"

namespace kinetic {

struct FireDecision {
    bool request_shot = false;
    bool mech_shot_counted = false;
    bool clear_force_shot = false;
};

class FireModeEngine {
public:
    void reset();

    /// Evaluates trigger events, timing windows, and eye readiness to decide whether to fire.
    /// Guarantees strict NXL 2025/2026 compliance (3 semi pulls, <=200ms kick-in/sustain,
    /// >=95,239 us hard spacing floor, and zero runaway trailing buffered shots).
    FireDecision update(TimestampUs now_us,
                        TriggerEvent trig_event,
                        bool trigger_held,
                        bool eye_ready,
                        bool eye_healthy,
                        bool eyes_raw_blocked,
                        bool sequencer_busy,
                        const MarkerProfile& cfg,
                        bool force_shot_request = false);

    bool is_ramping() const { return ramping_active_; }
    uint8_t pulls_in_string() const { return pulls_in_string_; }
    DurationUs min_shot_period_us(bool eye_healthy, const MarkerProfile& cfg) const;

private:
    bool has_fired_ = false;
    TimestampUs last_shot_us_ = 0ULL;

    bool has_pull_ = false;
    TimestampUs last_pull_us_ = 0ULL;
    TimestampUs ramp_dropped_us_ = 0ULL;

    uint8_t pulls_in_string_ = 0U;
    bool ramping_active_ = false;

    // Single pending shot flag for Semi/NXL/Burst/Response (never buffers past 1 waiting shot).
    bool pending_shot_ = false;
    TimestampUs pending_shot_since_us_ = 0ULL;
    uint8_t burst_remaining_ = 0U;
    bool auto_gate_open_ = false;
};

}  // namespace kinetic
