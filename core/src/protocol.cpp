#include "kinetic/protocol.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace kinetic {

namespace {

bool starts_with(const char* s, const char* prefix) {
    return std::strncmp(s, prefix, std::strlen(prefix)) == 0;
}

void trim_trailing(char* s) {
    size_t len = std::strlen(s);
    while (len > 0U && (s[len - 1U] == '\n' || s[len - 1U] == '\r' ||
                        s[len - 1U] == ' ' || s[len - 1U] == '\t')) {
        s[--len] = '\0';
    }
}

const char* skip_ws(const char* s) {
    while (*s == ' ' || *s == '\t') {
        ++s;
    }
    return s;
}

bool parse_u32(const char* s, uint32_t& out) {
    if (s == nullptr || *s == '\0') {
        return false;
    }
    for (const char* p = s; *p != '\0'; ++p) {
        if (*p < '0' || *p > '9') {
            return false;
        }
    }
    char* end = nullptr;
    unsigned long v = std::strtoul(s, &end, 10);
    if (end == s || *end != '\0') {
        return false;
    }
    out = static_cast<uint32_t>(v);
    return true;
}

size_t write_str(char* out, size_t cap, const char* text) {
    if (cap == 0U) return 0U;
    const int n = std::snprintf(out, cap, "%s", text);
    if (n < 0) return 0U;
    return (static_cast<size_t>(n) >= cap) ? (cap - 1U) : static_cast<size_t>(n);
}

}  // namespace

size_t process_command_line(const char* cmd_line,
                            ProtocolContext& ctx,
                            char* out_buf,
                            size_t out_cap) {
    if (cmd_line == nullptr || out_buf == nullptr || out_cap == 0U) {
        return 0U;
    }

    char buf[128]{};
    std::snprintf(buf, sizeof(buf), "%s", skip_ws(cmd_line));
    trim_trailing(buf);

    if (buf[0] == '\0') {
        return write_str(out_buf, out_cap, "ERR EMPTY\n");
    }

    if (std::strcmp(buf, "GET INFO") == 0) {
        const int n = std::snprintf(
            out_buf, out_cap,
            "{\"fw\":\"kinetic-1.0.0\",\"arch\":\"open-bolt-1sol\","
            "\"nxl_floor_us\":%llu,\"profile\":%u,\"tourney_lock\":%u}\n",
            static_cast<unsigned long long>(kNxlLegalFloorUs),
            static_cast<unsigned>(ctx.config.active_profile_index()),
            ctx.tourney_lock ? 1U : 0U);
        return (n < 0) ? 0U : ((static_cast<size_t>(n) >= out_cap) ? (out_cap - 1U) : static_cast<size_t>(n));
    }

    if (std::strcmp(buf, "GET CONFIG") == 0) {
        const MarkerProfile eff = ctx.config.effective_profile(ctx.tourney_lock);
        const int n = std::snprintf(
            out_buf, out_cap,
            "{\"profile\":%u,\"name\":\"%s\",\"tourney_lock\":%u,"
            "\"fire_mode\":%u,\"rof_on\":%u,\"rof_off\":%u,"
            "\"kick_shots\":%u,\"kick_bps\":%u,\"sustain_bps\":%u,\"restart_ms\":%u,"
            "\"pull_tm\":%u,\"rel_tm\":%u,\"debounce\":%u,\"slow_db\":%u,\"cycle_inhibit\":%u,"
            "\"eye_mode\":%u,\"eye_hw\":%u,\"empty_tm\":%u,\"bip\":%u,"
            "\"dwell\":%u,\"fsdo_dwell\":%u,\"fsdo_idle_s\":%u,"
            "\"peak_hold\":%u,\"peak_tm\":%u,\"hold_duty\":%u}\n",
            static_cast<unsigned>(ctx.config.active_profile_index()),
            eff.name,
            ctx.tourney_lock ? 1U : 0U,
            static_cast<unsigned>(eff.fire_mode),
            static_cast<unsigned>(eff.rof_cap_eyes_on_tenths),
            static_cast<unsigned>(eff.rof_cap_eyes_off_tenths),
            static_cast<unsigned>(eff.ramp_kick_in_shots),
            static_cast<unsigned>(eff.ramp_kick_in_bps_tenths),
            static_cast<unsigned>(eff.ramp_sustain_bps_tenths),
            static_cast<unsigned>(eff.ramp_restart_ms),
            static_cast<unsigned>(eff.pull_time_tenths_ms),
            static_cast<unsigned>(eff.release_time_tenths_ms),
            static_cast<unsigned>(eff.debounce_tenths_ms),
            static_cast<unsigned>(eff.slow_pull_extra_tenths_ms),
            static_cast<unsigned>(eff.cycle_inhibit_ms),
            static_cast<unsigned>(eff.eye_mode),
            static_cast<unsigned>(eff.eye_hardware),
            static_cast<unsigned>(eff.empty_time_tenths_ms),
            static_cast<unsigned>(eff.bip_delay_tenths_ms),
            static_cast<unsigned>(eff.dwell_tenths_ms),
            static_cast<unsigned>(eff.fsdo_dwell_tenths_ms),
            static_cast<unsigned>(eff.fsdo_idle_sec),
            eff.peak_hold_enable ? 1U : 0U,
            static_cast<unsigned>(eff.peak_time_tenths_ms),
            static_cast<unsigned>(eff.hold_duty_pct));
        return (n < 0) ? 0U : ((static_cast<size_t>(n) >= out_cap) ? (out_cap - 1U) : static_cast<size_t>(n));
    }

    if (std::strcmp(buf, "GET TELEM") == 0) {
        const MarkerProfile eff = ctx.config.effective_profile(ctx.tourney_lock);
        const int n = std::snprintf(
            out_buf, out_cap,
            "{\"shots\":%lu,\"lifetime\":%lu,\"live_bps\":%u,\"peak_bps\":%u,"
            "\"trig\":%u,\"ramp\":%u,\"ball\":%u,\"eye_health\":%u,"
            "\"eye_sig\":%ld,\"batt_mv\":%u,\"timer_s\":%u,\"fault\":%u,"
            "\"mode\":%u,\"profile\":%u}\n",
            static_cast<unsigned long>(ctx.telemetry.session_shots()),
            static_cast<unsigned long>(ctx.config.lifetime_shots()),
            static_cast<unsigned>(ctx.telemetry.live_shot_bps_tenths(ctx.now_us)),
            static_cast<unsigned>(ctx.telemetry.peak_shot_bps_tenths()),
            ctx.trigger_pulled ? 1U : 0U,
            ctx.ramping_active ? 1U : 0U,
            ctx.eyes.is_ball_ready(eff) ? 1U : 0U,
            static_cast<unsigned>(ctx.eyes.health(eff)),
            static_cast<long>(ctx.eyes.last_signal_delta()),
            static_cast<unsigned>(ctx.telemetry.last_battery_mv()),
            static_cast<unsigned>(ctx.telemetry.game_timer_remaining_sec(ctx.now_us)),
            static_cast<unsigned>(ctx.telemetry.last_fault()),
            static_cast<unsigned>(eff.fire_mode),
            static_cast<unsigned>(ctx.config.active_profile_index()));
        return (n < 0) ? 0U : ((static_cast<size_t>(n) >= out_cap) ? (out_cap - 1U) : static_cast<size_t>(n));
    }

    if (starts_with(buf, "SET ")) {
        const char* p = skip_ws(buf + 4);
        char key[48]{};
        size_t ki = 0U;
        while (*p != '\0' && *p != ' ' && *p != '\t' && ki + 1U < sizeof(key)) {
            key[ki++] = *p++;
        }
        key[ki] = '\0';
        const char* val_str = skip_ws(p);
        uint32_t val = 0U;
        if (key[0] == '\0' || !parse_u32(val_str, val)) {
            return write_str(out_buf, out_cap, "ERR BAD_SYNTAX\n");
        }
        const ParamResult res = ctx.config.set_param(key, val, ctx.tourney_lock);
        switch (res) {
            case ParamResult::Ok:
                ctx.config_dirty = true;
                return write_str(out_buf, out_cap, "OK\n");
            case ParamResult::TourneyLocked:
                ctx.telemetry.record_fault(ctx.now_us, FaultCode::TourneyLockedWrite);
                return write_str(out_buf, out_cap, "ERR TOURNEY_LOCKED\n");
            case ParamResult::OutOfRange:
                return write_str(out_buf, out_cap, "ERR OUT_OF_RANGE\n");
            case ParamResult::UnknownKey:
            default:
                return write_str(out_buf, out_cap, "ERR UNKNOWN_KEY\n");
        }
    }

    if (starts_with(buf, "PROFILE ")) {
        uint32_t idx = 0U;
        if (!parse_u32(skip_ws(buf + 8), idx) || idx >= kNumProfiles) {
            return write_str(out_buf, out_cap, "ERR OUT_OF_RANGE\n");
        }
        if (ctx.tourney_lock) {
            ctx.telemetry.record_fault(ctx.now_us, FaultCode::TourneyLockedWrite);
            return write_str(out_buf, out_cap, "ERR TOURNEY_LOCKED\n");
        }
        ctx.config.set_active_profile(static_cast<uint8_t>(idx), ctx.tourney_lock);
        ctx.config_dirty = true;
        return write_str(out_buf, out_cap, "OK\n");
    }

    if (std::strcmp(buf, "RESET DEFAULTS") == 0) {
        if (ctx.tourney_lock) {
            ctx.telemetry.record_fault(ctx.now_us, FaultCode::TourneyLockedWrite);
            return write_str(out_buf, out_cap, "ERR TOURNEY_LOCKED\n");
        }
        ctx.config.reset_defaults();
        ctx.config_dirty = true;
        return write_str(out_buf, out_cap, "OK\n");
    }

    if (std::strcmp(buf, "TIMER START") == 0) {
        ctx.telemetry.start_game_timer(ctx.now_us);
        return write_str(out_buf, out_cap, "OK\n");
    }
    if (std::strcmp(buf, "TIMER STOP") == 0) {
        ctx.telemetry.stop_game_timer(ctx.now_us);
        return write_str(out_buf, out_cap, "OK\n");
    }
    if (std::strcmp(buf, "TIMER RESET") == 0) {
        const MarkerProfile eff = ctx.config.effective_profile(ctx.tourney_lock);
        ctx.telemetry.reset_game_timer(eff.game_timer_sec);
        return write_str(out_buf, out_cap, "OK\n");
    }
    if (std::strcmp(buf, "STATS RESET") == 0) {
        ctx.telemetry.reset_session_stats();
        return write_str(out_buf, out_cap, "OK\n");
    }

    return write_str(out_buf, out_cap, "ERR UNKNOWN_CMD\n");
}

}  // namespace kinetic
