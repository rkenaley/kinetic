#pragma once

#include <cstdint>

namespace kinetic {

using TimestampUs = uint64_t;
using DurationUs = uint64_t;

/// Hard safety ceiling on a single solenoid energize pulse (35.0 ms).
constexpr DurationUs kMaxSafeDwellUs = 35000ULL;

/// Strict 2025/2026 NXL 10.50 BPS shot-spacing floor: ceil(10,000,000 / 105) = 95,239 us.
/// Guarantees integer shot intervals can never exceed 10.500 BPS.
constexpr DurationUs kNxlLegalFloorUs = 95239ULL;

/// NXL 5.0 BPS kick-in and sustain spacing limit (200.0 ms).
constexpr DurationUs kNxlPullWindowUs = 200000ULL;

/// NXL required initial semi-auto shots before ramping can engage on the 4th pull.
constexpr uint8_t kNxlKickInShots = 3U;

/// Converts a rate-of-fire cap expressed in tenths of a BPS (e.g. 102 = 10.2 BPS)
/// into a minimum inter-shot period in microseconds using ceiling division.
/// Returns 0 when bps_tenths == 0 (uncapped).
constexpr DurationUs bps_tenths_to_period_us(uint16_t bps_tenths) {
    if (bps_tenths == 0U) {
        return 0ULL;
    }
    return (10000000ULL + static_cast<DurationUs>(bps_tenths) - 1ULL) /
           static_cast<DurationUs>(bps_tenths);
}

enum class FireMode : uint8_t {
    Semi = 0,
    Nxl = 1,
    Ramp = 2,
    Burst = 3,
    Auto = 4,
    Response = 5,
    Mech = 6,
    DryFire = 7
};

enum class TriggerInputType : uint8_t {
    Microswitch = 0,
    OpticalDigital = 1,
    HallAnalog = 2
};

enum class EyeMode : uint8_t {
    Off = 0,
    Normal = 1,
    AlwaysOn = 2,
    Test = 3
};

enum class EyeHardwareType : uint8_t {
    BreakBeamDigital = 0,
    ReflectiveAnalog = 1
};

enum class EyeHealth : uint8_t {
    Disabled = 0,
    Good = 1,
    Warning = 2,
    Fault = 3
};

enum class FaultCode : uint8_t {
    None = 0,
    EyeTimeout = 1,
    EyeStuckBlocked = 2,
    Brownout = 3,
    DwellClamped = 4,
    ConfigCorrupt = 5,
    TourneyLockedWrite = 6
};

enum class LedPattern : uint8_t {
    Off = 0,
    Solid = 1,
    SlowBlink = 2,
    FastBlink = 3,
    Pulse = 4
};

struct HardwareInputs {
    /// Digital trigger assertion (true = pulled; active polarity already normalized by HAL).
    bool trigger_raw = false;
    /// Analog Hall/optical trigger ADC value (0..4095) when trigger_type == HallAnalog.
    uint16_t trigger_adc = 0U;

    /// Digital break-beam eye state (true = ball blocking beam / ball present).
    bool eye_ball_raw = false;
    /// Analog reflective eye ADC reading with IR emitter ON (0..4095).
    uint16_t eye_adc_on = 0U;
    /// Analog reflective eye ADC reading with IR emitter OFF for ambient cancellation (0..4095).
    uint16_t eye_adc_off = 0U;

    /// Physical tournament lock switch state (true = locked).
    bool tourney_lock = false;
    /// Power/menu auxiliary button state (true = pressed).
    bool power_button = false;
    /// Measured battery rail in millivolts (e.g. 3850 = 3.85 V).
    uint16_t battery_mv = 4000U;
};

struct HardwareOutputs {
    bool solenoid_active = false;
    uint8_t solenoid_pwm_pct = 0U;
    DurationUs solenoid_remaining_us = 0ULL;
    bool eye_tx_enable = false;
    uint8_t led_r = 0U;
    uint8_t led_g = 0U;
    uint8_t led_b = 0U;
    LedPattern led_pattern = LedPattern::Off;
    uint16_t buzzer_hz = 0U;
    bool sleep_requested = false;
};

}  // namespace kinetic
