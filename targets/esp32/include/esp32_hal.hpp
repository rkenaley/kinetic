#pragma once

#include <cstdint>

#include "kinetic/config.hpp"
#include "kinetic/hal.hpp"
#include "kinetic/types.hpp"

namespace kinetic::esp32 {

class Esp32BoardHal final : public hal::IBoardHal {
public:
    void init_hardware();

    TimestampUs micros() const override;
    HardwareInputs read_inputs() override;
    void apply_outputs(const HardwareOutputs& out) override;
    void enter_deep_sleep() override;

    void set_sensor_modes(TriggerInputType trig_type,
                          EyeHardwareType eye_hw,
                          bool ambient_cancel);

    /// Emergency hardware shutoff (used by safety checks & deep sleep).
    void force_solenoid_off();

private:
    void configure_solenoid_timer();
    static void solenoid_off_timer_cb(void* arg);

    TriggerInputType trig_type_ = TriggerInputType::Microswitch;
    EyeHardwareType eye_hw_ = EyeHardwareType::BreakBeamDigital;
    bool eye_ambient_cancel_ = true;
    bool sensor_modes_initialized_ = false;

    bool last_solenoid_active_ = false;
    uint8_t last_pwm_pct_ = 0U;
    volatile bool emergency_cutoff_fired_ = false;
    void* off_timer_ = nullptr;  // esp_timer_handle_t
};

class Esp32NvsStorage final : public hal::IStorageHal {
public:
    bool load_config(ConfigBlob& out_blob) override;
    bool save_config(const ConfigBlob& blob) override;
};

}  // namespace kinetic::esp32
