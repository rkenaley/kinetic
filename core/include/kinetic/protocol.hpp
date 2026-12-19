#pragma once

#include <cstddef>
#include <cstdint>

#include "kinetic/config.hpp"
#include "kinetic/eye_controller.hpp"
#include "kinetic/telemetry.hpp"
#include "kinetic/types.hpp"

namespace kinetic {

struct ProtocolContext {
    ConfigStore& config;
    Telemetry& telemetry;
    const EyeController& eyes;
    bool tourney_lock = false;
    bool trigger_pulled = false;
    bool ramping_active = false;
    TimestampUs now_us = 0ULL;
    bool config_dirty = false;
};

/// Processes one trimmed or untrimmed command line (`GET INFO`, `GET CONFIG`, `GET TELEM`,
/// `SET <key> <val>`, `PROFILE <0..3>`, `RESET DEFAULTS`, `TIMER START|STOP|RESET`, `STATS RESET`).
/// Writes null-terminated response into `out_buf` and returns bytes written (excluding NUL).
size_t process_command_line(const char* cmd_line,
                            ProtocolContext& ctx,
                            char* out_buf,
                            size_t out_cap);

}  // namespace kinetic
