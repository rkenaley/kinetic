#pragma once

#include <cstddef>

#include "kinetic/config.hpp"
#include "kinetic/eye_controller.hpp"
#include "kinetic/fire_mode.hpp"
#include "kinetic/protocol.hpp"
#include "kinetic/sequencer.hpp"
#include "kinetic/telemetry.hpp"
#include "kinetic/trigger_filter.hpp"
#include "kinetic/types.hpp"

namespace kinetic {

class BoardEngine {
public:
    void init(TimestampUs now_us);

    HardwareOutputs tick(TimestampUs now_us, const HardwareInputs& in);

    size_t handle_command(TimestampUs now_us,
                          const char* cmd_line,
                          char* out_buf,
                          size_t out_cap);

    bool consume_config_dirty();

    ConfigStore& config() { return config_; }
    const ConfigStore& config() const { return config_; }
    const TriggerFilter& trigger() const { return trigger_; }
    const EyeController& eyes() const { return eyes_; }
    const FireModeEngine& fire_mode() const { return fire_mode_; }
    const PneumaticSequencer& sequencer() const { return sequencer_; }
    const Telemetry& telemetry() const { return telemetry_; }
    bool last_tourney_lock() const { return last_tourney_lock_; }
    bool is_brownout() const { return brownout_active_; }

private:
    void compute_led(TimestampUs now_us,
                     const MarkerProfile& cfg,
                     HardwareOutputs& out) const;

    ConfigStore config_{};
    TriggerFilter trigger_{};
    EyeController eyes_{};
    FireModeEngine fire_mode_{};
    PneumaticSequencer sequencer_{};
    Telemetry telemetry_{};

    bool last_tourney_lock_ = false;
    bool brownout_active_ = false;
    bool config_dirty_ = false;
    bool last_power_btn_ = false;
    TimestampUs power_btn_down_us_ = 0ULL;
    bool eye_toggle_latched_ = false;
    bool force_shot_used_this_pull_ = false;
};

}  // namespace kinetic
