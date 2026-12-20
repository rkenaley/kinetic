#include <Arduino.h>

#include <cstring>

#include "ble_uart.hpp"
#include "board_pins.hpp"
#include "buzzer.hpp"
#include "esp32_hal.hpp"
#include "kinetic/board_engine.hpp"
#include "oled_ssd1306.hpp"

namespace {

kinetic::BoardEngine g_engine;
kinetic::esp32::Esp32BoardHal g_hal;
kinetic::esp32::Esp32NvsStorage g_storage;
kinetic::esp32::BleUartServer g_ble;
kinetic::esp32::OledSsd1306 g_oled;
kinetic::esp32::BuzzerPlayer g_buzzer;

char g_serial_cmd[128]{};
size_t g_serial_len = 0U;
char g_resp_buf[512]{};

kinetic::TimestampUs g_last_save_check_us = 0ULL;
kinetic::TimestampUs g_last_oled_us = 0ULL;
bool g_prev_lock = false;
bool g_prev_brownout = false;
size_t g_prev_fault_count = 0U;
bool g_cli_config_changed = false;

bool is_mutating_cmd(const char* cmd) {
    return std::strncmp(cmd, "SET ", 4) == 0 ||
           std::strncmp(cmd, "PROFILE ", 8) == 0 ||
           std::strncmp(cmd, "RESET", 5) == 0;
}

void poll_serial_cli(kinetic::TimestampUs now_us) {
    while (Serial.available() > 0) {
        const char c = static_cast<char>(Serial.read());
        if (c == '\n' || c == '\r') {
            if (g_serial_len > 0U) {
                g_serial_cmd[g_serial_len] = '\0';
                const size_t n = g_engine.handle_command(
                    now_us, g_serial_cmd, g_resp_buf, sizeof(g_resp_buf));
                if (n > 0U) {
                    if (is_mutating_cmd(g_serial_cmd) && std::strncmp(g_resp_buf, "OK", 2) == 0) {
                        g_cli_config_changed = true;
                    }
                    Serial.write(reinterpret_cast<const uint8_t*>(g_resp_buf), n);
                }
                g_serial_len = 0U;
            }
        } else if (g_serial_len + 1U < sizeof(g_serial_cmd)) {
            g_serial_cmd[g_serial_len++] = c;
        }
    }
}

void poll_ble_cli(kinetic::TimestampUs now_us) {
    char cmd[128]{};
    if (g_ble.pop_command(cmd, sizeof(cmd))) {
        const size_t n = g_engine.handle_command(now_us, cmd, g_resp_buf, sizeof(g_resp_buf));
        if (n > 0U) {
            if (is_mutating_cmd(cmd) && std::strncmp(g_resp_buf, "OK", 2) == 0) {
                g_cli_config_changed = true;
            }
            g_ble.send_response(g_resp_buf, n);
        }
    }
}

void update_status_cues(kinetic::TimestampUs now_us) {
    const bool lock_now = g_engine.last_tourney_lock();
    if (lock_now != g_prev_lock) {
        g_prev_lock = lock_now;
        g_buzzer.play(
            lock_now ? kinetic::esp32::BuzzerCue::LockOn : kinetic::esp32::BuzzerCue::LockOff,
            now_us);
    }

    const bool brownout_now = g_engine.is_brownout();
    if (brownout_now && !g_prev_brownout) {
        g_buzzer.play(kinetic::esp32::BuzzerCue::Brownout, now_us);
    }
    g_prev_brownout = brownout_now;

    const size_t fault_count = g_engine.telemetry().fault_count();
    if (fault_count != g_prev_fault_count) {
        g_prev_fault_count = fault_count;
        const kinetic::FaultCode code = g_engine.telemetry().last_fault();
        if (code == kinetic::FaultCode::EyeTimeout ||
            code == kinetic::FaultCode::EyeStuckBlocked) {
            g_buzzer.play(kinetic::esp32::BuzzerCue::EyeFault, now_us);
        }
    }
}

void update_oled(kinetic::TimestampUs now_us, const kinetic::MarkerProfile& eff) {
    if (!g_oled.is_present() || (now_us - g_last_oled_us) < 250000ULL) {
        return;
    }
    g_last_oled_us = now_us;

    kinetic::esp32::OledStatusView v{};
    v.profile_index = g_engine.config().active_profile_index();
    v.fire_mode = static_cast<uint8_t>(eff.fire_mode);
    v.eye_health = static_cast<uint8_t>(g_engine.eyes().health(eff));
    v.last_fault = static_cast<uint8_t>(g_engine.telemetry().last_fault());
    v.session_shots = g_engine.telemetry().session_shots();
    v.live_bps_tenths = g_engine.telemetry().live_shot_bps_tenths(now_us);
    v.battery_mv = g_engine.telemetry().last_battery_mv();
    v.tourney_lock = g_engine.last_tourney_lock();
    v.ramping = g_engine.fire_mode().is_ramping();
    v.ball_ready = g_engine.eyes().is_ball_ready(eff);
    v.ble_connected = g_ble.is_connected();
    g_oled.render_status(v);
}

}  // namespace

void setup() {
    // 1. Put solenoid pin LOW immediately before bringing up USB/BLE/OLED/Buzzer.
    g_hal.init_hardware();

    Serial.begin(115200);

    const kinetic::TimestampUs now_us = g_hal.micros();
    g_engine.init(now_us);

    kinetic::ConfigBlob loaded{};
    if (g_storage.load_config(loaded)) {
        g_engine.config().import_blob(loaded);
        g_engine.init(now_us);
    }

    const kinetic::MarkerProfile eff = g_engine.config().effective_profile(false);
    g_hal.set_sensor_modes(eff.trigger_type, eff.eye_hardware, eff.eye_ambient_cancel);

    g_ble.init();
    g_oled.init(kinetic::esp32::kPinI2cSda, kinetic::esp32::kPinI2cScl);
    g_buzzer.init(kinetic::esp32::kPinBuzzer);
    g_buzzer.play(kinetic::esp32::BuzzerCue::Boot, now_us);

    g_last_save_check_us = now_us;
    g_last_oled_us = now_us;
}

void loop() {
    const kinetic::TimestampUs now_us = g_hal.micros();

    const kinetic::MarkerProfile eff =
        g_engine.config().effective_profile(g_engine.last_tourney_lock());
    g_hal.set_sensor_modes(eff.trigger_type, eff.eye_hardware, eff.eye_ambient_cancel);

    const kinetic::HardwareInputs in = g_hal.read_inputs();
    const kinetic::HardwareOutputs out = g_engine.tick(now_us, in);
    g_hal.apply_outputs(out);

    g_buzzer.update(now_us);

    // Avoid blocking BLE/Serial/I2C/NVS writes while solenoid is energized.
    if (!out.solenoid_active) {
        update_status_cues(now_us);
        poll_serial_cli(now_us);
        poll_ble_cli(now_us);
        update_oled(now_us, eff);

        // Save config to NVS lazily (max once per 2s) when dirty to preserve flash life.
        if (now_us - g_last_save_check_us >= 2000000ULL) {
            g_last_save_check_us = now_us;
            if (g_engine.consume_config_dirty()) {
                kinetic::ConfigBlob blob{};
                g_engine.config().export_blob(blob);
                if (g_storage.save_config(blob) && g_cli_config_changed) {
                    g_buzzer.play(kinetic::esp32::BuzzerCue::ConfigSaved, now_us);
                }
                g_cli_config_changed = false;
            }
        }

        if (out.sleep_requested) {
            if (g_engine.consume_config_dirty()) {
                kinetic::ConfigBlob blob{};
                g_engine.config().export_blob(blob);
                g_storage.save_config(blob);
            }
            g_buzzer.silence();
            g_oled.set_power(false);
            g_hal.enter_deep_sleep();
            // If light-sleep fallback returned without rebooting, cleanly restore wake state.
            const kinetic::TimestampUs wake_us = g_hal.micros();
            g_engine.init(wake_us);
            g_oled.set_power(true);
            g_buzzer.play(kinetic::esp32::BuzzerCue::Boot, wake_us);
            g_last_save_check_us = wake_us;
            g_last_oled_us = wake_us;
        }
    }
}
