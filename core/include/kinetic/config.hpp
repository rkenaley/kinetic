#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "kinetic/types.hpp"

namespace kinetic {

constexpr uint32_t kConfigMagic = 0x4B494E31U;  // "KIN1"
constexpr uint16_t kConfigSchemaVersion = 1U;
constexpr size_t kNumProfiles = 4U;

struct MarkerProfile {
    char name[16];

    // Firing mode & ROF
    FireMode fire_mode;
    uint16_t rof_cap_eyes_on_tenths;   // 0 = uncapped, or 40..250 (4.0..25.0 BPS)
    uint16_t rof_cap_eyes_off_tenths;  // 40..150 (4.0..15.0 BPS)
    uint8_t ramp_kick_in_shots;        // 2..6
    uint16_t ramp_kick_in_bps_tenths;  // 30..80 (3.0..8.0 BPS)
    uint16_t ramp_sustain_bps_tenths;  // 30..80 (3.0..8.0 BPS)
    uint16_t ramp_restart_ms;          // 0..1000 ms
    uint8_t burst_count;               // 2..3

    // Trigger & Filters
    TriggerInputType trigger_type;
    uint16_t pull_time_tenths_ms;        // 5..200 (0.5..20.0 ms)
    uint16_t release_time_tenths_ms;     // 5..200 (0.5..20.0 ms)
    uint16_t debounce_tenths_ms;         // 10..300 (1.0..30.0 ms)
    uint16_t slow_pull_extra_tenths_ms;  // 0..150 (0.0..15.0 ms)
    uint16_t cycle_inhibit_ms;           // 0..40 ms
    uint16_t hall_pull_threshold;        // 100..4000
    uint16_t hall_release_threshold;     // 50..3950

    // Breech Sensor (Eyes)
    EyeMode eye_mode;
    EyeHardwareType eye_hardware;
    bool eye_ambient_cancel;
    uint16_t eye_adc_threshold;       // 50..4000
    uint16_t empty_time_tenths_ms;    // 5..200 (0.5..20.0 ms)
    uint16_t bip_delay_tenths_ms;     // 5..200 (0.5..20.0 ms)
    uint16_t eye_timeout_ms;          // 50..500 ms
    uint8_t eye_fault_strikes;        // 0..5 (0 = never fault)
    uint16_t force_shot_hold_ms;      // 0 or 250..2000 ms
    uint16_t eye_toggle_hold_ms;      // 0 or 1500..8000 ms

    // Solenoid / Valve Timing (v1 single-solenoid open-bolt)
    uint16_t dwell_tenths_ms;         // 10..300 (1.0..30.0 ms; clamped by kMaxSafeDwellUs)
    uint16_t fsdo_dwell_tenths_ms;    // 0..100 (0.0..10.0 ms)
    uint16_t fsdo_idle_sec;           // 5..120 s
    uint16_t loader_delay_tenths_ms;  // 0..150 (0.0..15.0 ms)
    bool peak_hold_enable;
    uint16_t peak_time_tenths_ms;     // 5..100 (0.5..10.0 ms)
    uint8_t hold_duty_pct;            // 20..100 %

    // Power & Game Timers
    uint8_t sleep_timeout_min;        // 0 (off) or 1..60 min
    uint16_t game_timer_sec;          // 60..3600 s
    uint16_t low_battery_mv;          // 2500..3600 mV
};

struct ConfigBlob {
    uint32_t magic;
    uint16_t schema_version;
    uint8_t active_profile;
    uint8_t reserved;
    std::array<MarkerProfile, kNumProfiles> profiles;
    uint32_t lifetime_shots;
    uint32_t crc32;
};

enum class ParamResult : uint8_t {
    Ok = 0,
    UnknownKey = 1,
    OutOfRange = 2,
    TourneyLocked = 3
};

/// Computes standard IEEE 802.3 CRC-32.
uint32_t compute_crc32(const uint8_t* data, size_t len);

/// Returns a factory default profile for slot 0..3.
MarkerProfile make_default_profile(uint8_t index);

class ConfigStore {
public:
    ConfigStore();

    void reset_defaults();

    /// Serializes the current config with an updated CRC32 into `out_blob`.
    void export_blob(ConfigBlob& out_blob) const;

    /// Validates magic, schema version, and CRC32. On failure, loads defaults and returns false.
    bool import_blob(const ConfigBlob& in_blob);

    uint8_t active_profile_index() const { return blob_.active_profile; }
    bool set_active_profile(uint8_t index, bool tourney_lock);

    const MarkerProfile& raw_profile() const { return blob_.profiles[blob_.active_profile]; }
    const MarkerProfile& raw_profile(uint8_t index) const;

    /// Returns a runtime-effective copy of the active profile, applying strict
    /// NXL & debounce safety clamps whenever `tourney_lock` is true.
    MarkerProfile effective_profile(bool tourney_lock) const;

    uint32_t lifetime_shots() const { return blob_.lifetime_shots; }
    void set_lifetime_shots(uint32_t shots) { blob_.lifetime_shots = shots; }
    void increment_lifetime_shots() { ++blob_.lifetime_shots; }

    ParamResult set_param(const char* key, uint32_t value, bool tourney_lock);
    bool get_param(const char* key, uint32_t& out_value) const;

private:
    ConfigBlob blob_{};
};

}  // namespace kinetic
