#include "kinetic/kinetic_c.h"

#include <cstring>
#include <new>

#include "kinetic/board_engine.hpp"

static_assert(sizeof(kinetic_inputs_t) == 12, "kinetic_inputs_t ABI size mismatch");
static_assert(sizeof(kinetic_outputs_t) == 24, "kinetic_outputs_t ABI size mismatch");
static_assert(sizeof(kinetic_telem_snapshot_t) == 36, "kinetic_telem_snapshot_t ABI size mismatch");

struct kinetic_engine {
    kinetic::BoardEngine cpp;
};

extern "C" {

KINETIC_API const char* kinetic_version(void) {
    return "kinetic-1.0.0";
}

KINETIC_API size_t kinetic_engine_sizeof(void) {
    return sizeof(kinetic_engine);
}

KINETIC_API size_t kinetic_engine_alignof(void) {
    return alignof(kinetic_engine);
}

KINETIC_API kinetic_engine_t* kinetic_engine_init_in_place(void* mem,
                                                           size_t mem_size,
                                                           uint64_t now_us) {
    if (mem == nullptr || mem_size < sizeof(kinetic_engine)) {
        return nullptr;
    }
    const uintptr_t addr = reinterpret_cast<uintptr_t>(mem);
    if ((addr % alignof(kinetic_engine)) != 0U) {
        return nullptr;
    }
    kinetic_engine* eng = new (mem) kinetic_engine();
    eng->cpp.init(now_us);
    return eng;
}

KINETIC_API void kinetic_engine_deinit_in_place(kinetic_engine_t* eng) {
    if (eng != nullptr) {
        eng->~kinetic_engine();
    }
}

#ifndef KINETIC_NO_HEAP
KINETIC_API kinetic_engine_t* kinetic_engine_create(uint64_t now_us) {
    kinetic_engine* eng = new (std::nothrow) kinetic_engine();
    if (eng != nullptr) {
        eng->cpp.init(now_us);
    }
    return eng;
}

KINETIC_API void kinetic_engine_destroy(kinetic_engine_t* eng) {
    delete eng;
}
#endif

KINETIC_API void kinetic_engine_reset(kinetic_engine_t* eng, uint64_t now_us) {
    if (eng != nullptr) {
        eng->cpp.init(now_us);
    }
}

KINETIC_API void kinetic_engine_tick(kinetic_engine_t* eng,
                                     uint64_t now_us,
                                     const kinetic_inputs_t* in,
                                     kinetic_outputs_t* out) {
    if (eng == nullptr || in == nullptr || out == nullptr) {
        return;
    }
    kinetic::HardwareInputs cpp_in{};
    cpp_in.trigger_raw = (in->trigger_raw != 0U);
    cpp_in.eye_ball_raw = (in->eye_ball_raw != 0U);
    cpp_in.tourney_lock = (in->tourney_lock != 0U);
    cpp_in.power_button = (in->power_button != 0U);
    cpp_in.trigger_adc = in->trigger_adc;
    cpp_in.eye_adc_on = in->eye_adc_on;
    cpp_in.eye_adc_off = in->eye_adc_off;
    cpp_in.battery_mv = in->battery_mv;

    const kinetic::HardwareOutputs cpp_out = eng->cpp.tick(now_us, cpp_in);

    std::memset(out, 0, sizeof(*out));
    out->solenoid_remaining_us = cpp_out.solenoid_remaining_us;
    out->buzzer_hz = cpp_out.buzzer_hz;
    out->solenoid_active = cpp_out.solenoid_active ? 1U : 0U;
    out->solenoid_pwm_pct = cpp_out.solenoid_pwm_pct;
    out->eye_tx_enable = cpp_out.eye_tx_enable ? 1U : 0U;
    out->led_r = cpp_out.led_r;
    out->led_g = cpp_out.led_g;
    out->led_b = cpp_out.led_b;
    out->led_pattern = static_cast<uint8_t>(cpp_out.led_pattern);
    out->sleep_requested = cpp_out.sleep_requested ? 1U : 0U;
}

KINETIC_API size_t kinetic_engine_handle_cmd(kinetic_engine_t* eng,
                                           uint64_t now_us,
                                           const char* cmd,
                                           char* out_buf,
                                           size_t out_cap) {
    if (eng == nullptr || cmd == nullptr || out_buf == nullptr || out_cap == 0U) {
        return 0U;
    }
    return eng->cpp.handle_command(now_us, cmd, out_buf, out_cap);
}

KINETIC_API void kinetic_engine_get_telem(const kinetic_engine_t* eng,
                                          uint64_t now_us,
                                          kinetic_telem_snapshot_t* out_telem) {
    if (eng == nullptr || out_telem == nullptr) {
        return;
    }
    const kinetic::MarkerProfile cfg =
        eng->cpp.config().effective_profile(eng->cpp.last_tourney_lock());
    const kinetic::Telemetry& t = eng->cpp.telemetry();
    const kinetic::EyeController& eyes = eng->cpp.eyes();

    out_telem->session_shots = t.session_shots();
    out_telem->lifetime_shots = eng->cpp.config().lifetime_shots();
    out_telem->session_pulls = t.session_pulls();
    out_telem->eye_signal_delta = eyes.last_signal_delta();
    out_telem->live_shot_bps_tenths = t.live_shot_bps_tenths(now_us);
    out_telem->peak_shot_bps_tenths = t.peak_shot_bps_tenths();
    out_telem->live_pull_bps_tenths = t.live_pull_bps_tenths(now_us);
    out_telem->peak_pull_bps_tenths = t.peak_pull_bps_tenths();
    out_telem->battery_mv = t.last_battery_mv();
    out_telem->game_timer_remaining_sec = t.game_timer_remaining_sec(now_us);
    out_telem->active_profile = eng->cpp.config().active_profile_index();
    out_telem->fire_mode = static_cast<uint8_t>(cfg.fire_mode);
    out_telem->eye_health = static_cast<uint8_t>(eyes.health(cfg));
    out_telem->last_fault = static_cast<uint8_t>(t.last_fault());
    out_telem->trigger_pulled = eng->cpp.trigger().is_pulled() ? 1U : 0U;
    out_telem->ramping_active = eng->cpp.fire_mode().is_ramping() ? 1U : 0U;
    out_telem->ball_ready = eyes.is_ball_ready(cfg) ? 1U : 0U;
    out_telem->brownout = eng->cpp.is_brownout() ? 1U : 0U;
}

KINETIC_API size_t kinetic_config_blob_size(void) {
    return sizeof(kinetic::ConfigBlob);
}

KINETIC_API int kinetic_engine_export_config(const kinetic_engine_t* eng,
                                             void* out_blob,
                                             size_t blob_cap) {
    if (eng == nullptr || out_blob == nullptr || blob_cap < sizeof(kinetic::ConfigBlob)) {
        return 0;
    }
    kinetic::ConfigBlob blob{};
    eng->cpp.config().export_blob(blob);
    std::memcpy(out_blob, &blob, sizeof(blob));
    return 1;
}

KINETIC_API int kinetic_engine_import_config(kinetic_engine_t* eng,
                                             const void* blob,
                                             size_t blob_size,
                                             uint64_t now_us) {
    if (eng == nullptr || blob == nullptr || blob_size != sizeof(kinetic::ConfigBlob)) {
        return 0;
    }
    kinetic::ConfigBlob tmp{};
    std::memcpy(&tmp, blob, sizeof(tmp));
    const bool ok = eng->cpp.config().import_blob(tmp);
    eng->cpp.init(now_us);
    return ok ? 1 : 0;
}

} /* extern "C" */
