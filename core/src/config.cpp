#include "kinetic/config.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace kinetic {

namespace {

bool str_eq(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    return std::strcmp(a, b) == 0;
}

void copy_name(char (&dst)[16], const char* src) {
    std::memset(dst, 0, sizeof(dst));
    if (src == nullptr) {
        return;
    }
    for (size_t i = 0; i + 1U < sizeof(dst) && src[i] != '\0'; ++i) {
        dst[i] = src[i];
    }
}

uint16_t clamp_u16(uint32_t v, uint16_t lo, uint16_t hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return static_cast<uint16_t>(v);
}

uint8_t clamp_u8(uint32_t v, uint8_t lo, uint8_t hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return static_cast<uint8_t>(v);
}

bool is_locked_param(const char* key) {
    return str_eq(key, "fire_mode") ||
           str_eq(key, "rof_cap_eyes_on_tenths") ||
           str_eq(key, "ramp_kick_in_shots") ||
           str_eq(key, "ramp_kick_in_bps_tenths") ||
           str_eq(key, "ramp_sustain_bps_tenths") ||
           str_eq(key, "ramp_restart_ms") ||
           str_eq(key, "burst_count") ||
           str_eq(key, "pull_time_tenths_ms") ||
           str_eq(key, "release_time_tenths_ms") ||
           str_eq(key, "debounce_tenths_ms");
}

}  // namespace

uint32_t compute_crc32(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFU;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8U; ++bit) {
            const uint32_t mask = (crc & 1U) ? 0xEDB88320U : 0U;
            crc = (crc >> 1U) ^ mask;
        }
    }
    return ~crc;
}

MarkerProfile make_default_profile(uint8_t index) {
    MarkerProfile p{};
    p.fire_mode = FireMode::Nxl;
    p.rof_cap_eyes_on_tenths = 102U;   // 10.2 BPS default safety margin
    p.rof_cap_eyes_off_tenths = 80U;   // 8.0 BPS eyes off
    p.ramp_kick_in_shots = 3U;
    p.ramp_kick_in_bps_tenths = 50U;   // 5.0 BPS
    p.ramp_sustain_bps_tenths = 50U;   // 5.0 BPS
    p.ramp_restart_ms = 0U;
    p.burst_count = 3U;

    p.trigger_type = TriggerInputType::Microswitch;
    p.pull_time_tenths_ms = 20U;        // 2.0 ms
    p.release_time_tenths_ms = 20U;     // 2.0 ms
    p.debounce_tenths_ms = 50U;         // 5.0 ms
    p.slow_pull_extra_tenths_ms = 30U;  // 3.0 ms
    p.cycle_inhibit_ms = 0U;
    p.hall_pull_threshold = 2400U;
    p.hall_release_threshold = 1800U;

    p.eye_mode = EyeMode::Normal;
    p.eye_hardware = EyeHardwareType::BreakBeamDigital;
    p.eye_ambient_cancel = true;
    p.eye_adc_threshold = 600U;
    p.empty_time_tenths_ms = 30U;  // 3.0 ms
    p.bip_delay_tenths_ms = 20U;   // 2.0 ms
    p.eye_timeout_ms = 125U;
    p.eye_fault_strikes = 3U;
    p.force_shot_hold_ms = 500U;
    p.eye_toggle_hold_ms = 5000U;

    p.dwell_tenths_ms = 100U;      // 10.0 ms
    p.fsdo_dwell_tenths_ms = 15U;  // 1.5 ms
    p.fsdo_idle_sec = 15U;
    p.loader_delay_tenths_ms = 0U;
    p.peak_hold_enable = false;
    p.peak_time_tenths_ms = 20U;   // 2.0 ms
    p.hold_duty_pct = 50U;

    p.sleep_timeout_min = 15U;
    p.game_timer_sec = 600U;       // 10 min
    p.low_battery_mv = 3200U;

    switch (index) {
        case 0:
            copy_name(p.name, "NXL 10.2");
            break;
        case 1:
            copy_name(p.name, "Rec Semi 10.0");
            p.fire_mode = FireMode::Semi;
            p.rof_cap_eyes_on_tenths = 100U;
            break;
        case 2:
            copy_name(p.name, "Cold Weather");
            p.fire_mode = FireMode::Nxl;
            p.dwell_tenths_ms = 120U;
            p.fsdo_dwell_tenths_ms = 25U;
            p.fsdo_idle_sec = 10U;
            break;
        case 3:
        default:
            copy_name(p.name, "Mech Telemetry");
            p.fire_mode = FireMode::Mech;
            p.eye_mode = EyeMode::Off;
            break;
    }
    return p;
}

ConfigStore::ConfigStore() {
    reset_defaults();
}

void ConfigStore::reset_defaults() {
    std::memset(&blob_, 0, sizeof(blob_));
    blob_.magic = kConfigMagic;
    blob_.schema_version = kConfigSchemaVersion;
    blob_.active_profile = 0U;
    for (uint8_t i = 0; i < kNumProfiles; ++i) {
        blob_.profiles[i] = make_default_profile(i);
    }
    blob_.lifetime_shots = 0U;
    blob_.crc32 = compute_crc32(reinterpret_cast<const uint8_t*>(&blob_),
                                offsetof(ConfigBlob, crc32));
}

void ConfigStore::export_blob(ConfigBlob& out_blob) const {
    out_blob = blob_;
    out_blob.magic = kConfigMagic;
    out_blob.schema_version = kConfigSchemaVersion;
    out_blob.crc32 = compute_crc32(reinterpret_cast<const uint8_t*>(&out_blob),
                                   offsetof(ConfigBlob, crc32));
}

bool ConfigStore::import_blob(const ConfigBlob& in_blob) {
    if (in_blob.magic != kConfigMagic ||
        in_blob.schema_version != kConfigSchemaVersion ||
        in_blob.active_profile >= kNumProfiles) {
        reset_defaults();
        return false;
    }
    const uint32_t expected_crc = compute_crc32(
        reinterpret_cast<const uint8_t*>(&in_blob), offsetof(ConfigBlob, crc32));
    if (in_blob.crc32 != expected_crc) {
        reset_defaults();
        return false;
    }
    blob_ = in_blob;
    return true;
}

bool ConfigStore::set_active_profile(uint8_t index, bool tourney_lock) {
    if (index >= kNumProfiles || tourney_lock) {
        return false;
    }
    blob_.active_profile = index;
    return true;
}

const MarkerProfile& ConfigStore::raw_profile(uint8_t index) const {
    if (index >= kNumProfiles) {
        return blob_.profiles[0];
    }
    return blob_.profiles[index];
}

MarkerProfile ConfigStore::effective_profile(bool tourney_lock) const {
    MarkerProfile eff = blob_.profiles[blob_.active_profile];

    // Hard safety clamps always active
    eff.dwell_tenths_ms = clamp_u16(eff.dwell_tenths_ms, 10U, 300U);
    eff.hold_duty_pct = clamp_u8(eff.hold_duty_pct, 20U, 100U);

    if (eff.fire_mode == FireMode::Nxl) {
        if (eff.rof_cap_eyes_on_tenths == 0U || eff.rof_cap_eyes_on_tenths > 105U) {
            eff.rof_cap_eyes_on_tenths = 105U;
        }
        if (eff.rof_cap_eyes_off_tenths > 105U) {
            eff.rof_cap_eyes_off_tenths = 105U;
        }
        eff.ramp_kick_in_shots = kNxlKickInShots;
        eff.ramp_kick_in_bps_tenths = 50U;
        eff.ramp_sustain_bps_tenths = 50U;
        eff.ramp_restart_ms = 0U;
    }

    if (tourney_lock) {
        if (eff.fire_mode != FireMode::Semi &&
            eff.fire_mode != FireMode::Nxl &&
            eff.fire_mode != FireMode::Mech &&
            eff.fire_mode != FireMode::DryFire) {
            eff.fire_mode = FireMode::Nxl;
        }
        if (eff.rof_cap_eyes_on_tenths == 0U || eff.rof_cap_eyes_on_tenths > 105U) {
            eff.rof_cap_eyes_on_tenths = 105U;
        }
        if (eff.rof_cap_eyes_off_tenths > 105U) {
            eff.rof_cap_eyes_off_tenths = 105U;
        }
        eff.ramp_kick_in_shots = std::max<uint8_t>(eff.ramp_kick_in_shots, kNxlKickInShots);
        eff.ramp_kick_in_bps_tenths = std::max<uint16_t>(eff.ramp_kick_in_bps_tenths, 50U);
        eff.ramp_sustain_bps_tenths = std::max<uint16_t>(eff.ramp_sustain_bps_tenths, 50U);
        eff.ramp_restart_ms = 0U;

        eff.pull_time_tenths_ms = std::max<uint16_t>(eff.pull_time_tenths_ms, 10U);
        eff.release_time_tenths_ms = std::max<uint16_t>(eff.release_time_tenths_ms, 10U);
        eff.debounce_tenths_ms = std::max<uint16_t>(eff.debounce_tenths_ms, 10U);
    }

    return eff;
}

ParamResult ConfigStore::set_param(const char* key, uint32_t value, bool tourney_lock) {
    if (key == nullptr) {
        return ParamResult::UnknownKey;
    }
    if (tourney_lock && is_locked_param(key)) {
        return ParamResult::TourneyLocked;
    }

    MarkerProfile& p = blob_.profiles[blob_.active_profile];

    if (str_eq(key, "fire_mode")) {
        if (value > static_cast<uint32_t>(FireMode::DryFire)) return ParamResult::OutOfRange;
        p.fire_mode = static_cast<FireMode>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "rof_cap_eyes_on_tenths")) {
        if (value != 0U && (value < 40U || value > 250U)) return ParamResult::OutOfRange;
        p.rof_cap_eyes_on_tenths = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "rof_cap_eyes_off_tenths")) {
        if (value < 40U || value > 150U) return ParamResult::OutOfRange;
        p.rof_cap_eyes_off_tenths = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "ramp_kick_in_shots")) {
        if (value < 2U || value > 6U) return ParamResult::OutOfRange;
        p.ramp_kick_in_shots = static_cast<uint8_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "ramp_kick_in_bps_tenths")) {
        if (value < 30U || value > 80U) return ParamResult::OutOfRange;
        p.ramp_kick_in_bps_tenths = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "ramp_sustain_bps_tenths")) {
        if (value < 30U || value > 80U) return ParamResult::OutOfRange;
        p.ramp_sustain_bps_tenths = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "ramp_restart_ms")) {
        if (value > 1000U) return ParamResult::OutOfRange;
        p.ramp_restart_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "burst_count")) {
        if (value < 2U || value > 3U) return ParamResult::OutOfRange;
        p.burst_count = static_cast<uint8_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "trigger_type")) {
        if (value > static_cast<uint32_t>(TriggerInputType::HallAnalog)) return ParamResult::OutOfRange;
        p.trigger_type = static_cast<TriggerInputType>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "pull_time_tenths_ms")) {
        if (value < 5U || value > 200U) return ParamResult::OutOfRange;
        p.pull_time_tenths_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "release_time_tenths_ms")) {
        if (value < 5U || value > 200U) return ParamResult::OutOfRange;
        p.release_time_tenths_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "debounce_tenths_ms")) {
        if (value < 10U || value > 300U) return ParamResult::OutOfRange;
        p.debounce_tenths_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "slow_pull_extra_tenths_ms")) {
        if (value > 150U) return ParamResult::OutOfRange;
        p.slow_pull_extra_tenths_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "cycle_inhibit_ms")) {
        if (value > 40U) return ParamResult::OutOfRange;
        p.cycle_inhibit_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "hall_pull_threshold")) {
        if (value < 100U || value > 4000U || value <= p.hall_release_threshold) return ParamResult::OutOfRange;
        p.hall_pull_threshold = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "hall_release_threshold")) {
        if (value < 50U || value > 3950U || value >= p.hall_pull_threshold) return ParamResult::OutOfRange;
        p.hall_release_threshold = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "eye_mode")) {
        if (value > static_cast<uint32_t>(EyeMode::Test)) return ParamResult::OutOfRange;
        p.eye_mode = static_cast<EyeMode>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "eye_hardware")) {
        if (value > static_cast<uint32_t>(EyeHardwareType::ReflectiveAnalog)) return ParamResult::OutOfRange;
        p.eye_hardware = static_cast<EyeHardwareType>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "eye_ambient_cancel")) {
        if (value > 1U) return ParamResult::OutOfRange;
        p.eye_ambient_cancel = (value != 0U);
        return ParamResult::Ok;
    }
    if (str_eq(key, "eye_adc_threshold")) {
        if (value < 50U || value > 4000U) return ParamResult::OutOfRange;
        p.eye_adc_threshold = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "empty_time_tenths_ms")) {
        if (value < 5U || value > 200U) return ParamResult::OutOfRange;
        p.empty_time_tenths_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "bip_delay_tenths_ms")) {
        if (value < 5U || value > 200U) return ParamResult::OutOfRange;
        p.bip_delay_tenths_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "eye_timeout_ms")) {
        if (value < 50U || value > 500U) return ParamResult::OutOfRange;
        p.eye_timeout_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "eye_fault_strikes")) {
        if (value > 5U) return ParamResult::OutOfRange;
        p.eye_fault_strikes = static_cast<uint8_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "force_shot_hold_ms")) {
        if (value != 0U && (value < 250U || value > 2000U)) return ParamResult::OutOfRange;
        p.force_shot_hold_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "eye_toggle_hold_ms")) {
        if (value != 0U && (value < 1500U || value > 8000U)) return ParamResult::OutOfRange;
        p.eye_toggle_hold_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "dwell_tenths_ms")) {
        if (value < 10U || value > 300U) return ParamResult::OutOfRange;
        p.dwell_tenths_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "fsdo_dwell_tenths_ms")) {
        if (value > 100U) return ParamResult::OutOfRange;
        p.fsdo_dwell_tenths_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "fsdo_idle_sec")) {
        if (value < 5U || value > 120U) return ParamResult::OutOfRange;
        p.fsdo_idle_sec = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "loader_delay_tenths_ms")) {
        if (value > 150U) return ParamResult::OutOfRange;
        p.loader_delay_tenths_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "peak_hold_enable")) {
        if (value > 1U) return ParamResult::OutOfRange;
        p.peak_hold_enable = (value != 0U);
        return ParamResult::Ok;
    }
    if (str_eq(key, "peak_time_tenths_ms")) {
        if (value < 5U || value > 100U) return ParamResult::OutOfRange;
        p.peak_time_tenths_ms = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "hold_duty_pct")) {
        if (value < 20U || value > 100U) return ParamResult::OutOfRange;
        p.hold_duty_pct = static_cast<uint8_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "sleep_timeout_min")) {
        if (value > 60U) return ParamResult::OutOfRange;
        p.sleep_timeout_min = static_cast<uint8_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "game_timer_sec")) {
        if (value < 60U || value > 3600U) return ParamResult::OutOfRange;
        p.game_timer_sec = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }
    if (str_eq(key, "low_battery_mv")) {
        if (value < 2500U || value > 3600U) return ParamResult::OutOfRange;
        p.low_battery_mv = static_cast<uint16_t>(value);
        return ParamResult::Ok;
    }

    return ParamResult::UnknownKey;
}

bool ConfigStore::get_param(const char* key, uint32_t& out_value) const {
    if (key == nullptr) return false;
    const MarkerProfile& p = blob_.profiles[blob_.active_profile];

    if (str_eq(key, "fire_mode")) { out_value = static_cast<uint32_t>(p.fire_mode); return true; }
    if (str_eq(key, "rof_cap_eyes_on_tenths")) { out_value = p.rof_cap_eyes_on_tenths; return true; }
    if (str_eq(key, "rof_cap_eyes_off_tenths")) { out_value = p.rof_cap_eyes_off_tenths; return true; }
    if (str_eq(key, "ramp_kick_in_shots")) { out_value = p.ramp_kick_in_shots; return true; }
    if (str_eq(key, "ramp_kick_in_bps_tenths")) { out_value = p.ramp_kick_in_bps_tenths; return true; }
    if (str_eq(key, "ramp_sustain_bps_tenths")) { out_value = p.ramp_sustain_bps_tenths; return true; }
    if (str_eq(key, "ramp_restart_ms")) { out_value = p.ramp_restart_ms; return true; }
    if (str_eq(key, "burst_count")) { out_value = p.burst_count; return true; }
    if (str_eq(key, "trigger_type")) { out_value = static_cast<uint32_t>(p.trigger_type); return true; }
    if (str_eq(key, "pull_time_tenths_ms")) { out_value = p.pull_time_tenths_ms; return true; }
    if (str_eq(key, "release_time_tenths_ms")) { out_value = p.release_time_tenths_ms; return true; }
    if (str_eq(key, "debounce_tenths_ms")) { out_value = p.debounce_tenths_ms; return true; }
    if (str_eq(key, "slow_pull_extra_tenths_ms")) { out_value = p.slow_pull_extra_tenths_ms; return true; }
    if (str_eq(key, "cycle_inhibit_ms")) { out_value = p.cycle_inhibit_ms; return true; }
    if (str_eq(key, "hall_pull_threshold")) { out_value = p.hall_pull_threshold; return true; }
    if (str_eq(key, "hall_release_threshold")) { out_value = p.hall_release_threshold; return true; }
    if (str_eq(key, "eye_mode")) { out_value = static_cast<uint32_t>(p.eye_mode); return true; }
    if (str_eq(key, "eye_hardware")) { out_value = static_cast<uint32_t>(p.eye_hardware); return true; }
    if (str_eq(key, "eye_ambient_cancel")) { out_value = p.eye_ambient_cancel ? 1U : 0U; return true; }
    if (str_eq(key, "eye_adc_threshold")) { out_value = p.eye_adc_threshold; return true; }
    if (str_eq(key, "empty_time_tenths_ms")) { out_value = p.empty_time_tenths_ms; return true; }
    if (str_eq(key, "bip_delay_tenths_ms")) { out_value = p.bip_delay_tenths_ms; return true; }
    if (str_eq(key, "eye_timeout_ms")) { out_value = p.eye_timeout_ms; return true; }
    if (str_eq(key, "eye_fault_strikes")) { out_value = p.eye_fault_strikes; return true; }
    if (str_eq(key, "force_shot_hold_ms")) { out_value = p.force_shot_hold_ms; return true; }
    if (str_eq(key, "eye_toggle_hold_ms")) { out_value = p.eye_toggle_hold_ms; return true; }
    if (str_eq(key, "dwell_tenths_ms")) { out_value = p.dwell_tenths_ms; return true; }
    if (str_eq(key, "fsdo_dwell_tenths_ms")) { out_value = p.fsdo_dwell_tenths_ms; return true; }
    if (str_eq(key, "fsdo_idle_sec")) { out_value = p.fsdo_idle_sec; return true; }
    if (str_eq(key, "loader_delay_tenths_ms")) { out_value = p.loader_delay_tenths_ms; return true; }
    if (str_eq(key, "peak_hold_enable")) { out_value = p.peak_hold_enable ? 1U : 0U; return true; }
    if (str_eq(key, "peak_time_tenths_ms")) { out_value = p.peak_time_tenths_ms; return true; }
    if (str_eq(key, "hold_duty_pct")) { out_value = p.hold_duty_pct; return true; }
    if (str_eq(key, "sleep_timeout_min")) { out_value = p.sleep_timeout_min; return true; }
    if (str_eq(key, "game_timer_sec")) { out_value = p.game_timer_sec; return true; }
    if (str_eq(key, "low_battery_mv")) { out_value = p.low_battery_mv; return true; }
    return false;
}

}  // namespace kinetic
