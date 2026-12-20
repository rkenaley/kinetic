#include "esp32_hal.hpp"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include <esp_timer.h>

#include <cstring>

#include "board_pins.hpp"

namespace kinetic::esp32 {

namespace {

volatile bool g_trigger_isr_edge = false;

void IRAM_ATTR on_trigger_change() {
    g_trigger_isr_edge = true;
}

uint8_t duty_pct_to_u8(uint8_t pct) {
    if (pct == 0U) return 0U;
    if (pct >= 100U) return 255U;
    return static_cast<uint8_t>((static_cast<uint16_t>(pct) * 255U) / 100U);
}

bool read_active(int pin, bool active_low) {
    const int lvl = digitalRead(pin);
    return active_low ? (lvl == LOW) : (lvl == HIGH);
}

}  // namespace

void Esp32BoardHal::solenoid_off_timer_cb(void* arg) {
    auto* self = static_cast<Esp32BoardHal*>(arg);
    if (self != nullptr) {
        // Hardware backup shutoff from ESP_TIMER_TASK: zero LEDC duty without
        // detaching periman or mutating main-loop non-atomic state.
        ledcWrite(kPinSolenoid, 0);
        self->emergency_cutoff_fired_ = true;
    }
}

void Esp32BoardHal::configure_solenoid_timer() {
    esp_timer_create_args_t args{};
    args.callback = &Esp32BoardHal::solenoid_off_timer_cb;
    args.arg = this;
    args.dispatch_method = ESP_TIMER_TASK;
    args.name = "kinetic_dwell_off";
    esp_timer_handle_t handle = nullptr;
    if (esp_timer_create(&args, &handle) == ESP_OK) {
        off_timer_ = handle;
    }
}

void Esp32BoardHal::init_hardware() {
    // 1. SAFETY FIRST: drive solenoid gate LOW before any other peripheral init.
    pinMode(kPinSolenoid, OUTPUT);
    digitalWrite(kPinSolenoid, LOW);

    // 2. Inputs with internal pull-ups (external ESD/filter recommended on carrier PCB).
    pinMode(kPinTrigger, INPUT_PULLUP);
    pinMode(kPinTourneyLock, INPUT_PULLUP);
    pinMode(kPinPowerBtn, INPUT_PULLUP);
    pinMode(kPinEyeTx, OUTPUT);
    digitalWrite(kPinEyeTx, LOW);
    pinMode(kPinEyeRx, INPUT_PULLUP);

#if defined(KINETIC_BOARD_DEVKITC6)
    pinMode(kPinLedR, OUTPUT);
    pinMode(kPinLedG, OUTPUT);
    pinMode(kPinLedB, OUTPUT);
    digitalWrite(kPinLedR, LOW);
    digitalWrite(kPinLedG, LOW);
    digitalWrite(kPinLedB, LOW);
#else
    pinMode(kPinLedStatus, OUTPUT);
    digitalWrite(kPinLedStatus, HIGH);  // XIAO built-in LED is active LOW
#endif

    pinMode(kPinBuzzer, OUTPUT);
    digitalWrite(kPinBuzzer, LOW);

    // 3. Configure 12-bit ADC for battery, reflective eyes, and Hall trigger.
    analogReadResolution(12);

    // 4. Configure silent 20 kHz LEDC PWM for optional Peak-and-Hold solenoid drive.
    ledcAttach(kPinSolenoid, kSolenoidPwmFreqHz, kSolenoidPwmResBits);
    ledcWrite(kPinSolenoid, 0);

    // 5. High-resolution one-shot hardware timer for jitter-free dwell shutoff.
    configure_solenoid_timer();

    // 6. Trigger edge ISR latch.
    attachInterrupt(digitalPinToInterrupt(kPinTrigger), on_trigger_change, CHANGE);
}

void Esp32BoardHal::set_sensor_modes(TriggerInputType trig_type,
                                     EyeHardwareType eye_hw,
                                     bool ambient_cancel) {
    if (!sensor_modes_initialized_ || trig_type != trig_type_) {
        if (trig_type == TriggerInputType::HallAnalog) {
            detachInterrupt(digitalPinToInterrupt(kPinTrigger));
            pinMode(kPinTrigger, INPUT);
        } else {
            pinMode(kPinTrigger, INPUT_PULLUP);
            attachInterrupt(digitalPinToInterrupt(kPinTrigger), on_trigger_change, CHANGE);
        }
    }
    if (!sensor_modes_initialized_ || eye_hw != eye_hw_) {
        if (eye_hw == EyeHardwareType::ReflectiveAnalog) {
            pinMode(kPinEyeRx, INPUT);
        } else {
            pinMode(kPinEyeRx, INPUT_PULLUP);
        }
    }
    trig_type_ = trig_type;
    eye_hw_ = eye_hw;
    eye_ambient_cancel_ = ambient_cancel;
    sensor_modes_initialized_ = true;
}

TimestampUs Esp32BoardHal::micros() const {
    return static_cast<TimestampUs>(esp_timer_get_time());
}

HardwareInputs Esp32BoardHal::read_inputs() {
    HardwareInputs in{};
    g_trigger_isr_edge = false;

    if (trig_type_ == TriggerInputType::HallAnalog) {
        in.trigger_adc = static_cast<uint16_t>(analogRead(kPinTrigger));
        in.trigger_raw = false;
    } else {
        in.trigger_raw = read_active(kPinTrigger, kTriggerActiveLow);
    }

    if (eye_hw_ == EyeHardwareType::ReflectiveAnalog) {
        if (eye_ambient_cancel_) {
            digitalWrite(kPinEyeTx, LOW);
            delayMicroseconds(40);
            in.eye_adc_off = static_cast<uint16_t>(analogRead(kPinEyeRx));
        } else {
            in.eye_adc_off = 0U;
        }
        digitalWrite(kPinEyeTx, HIGH);
        delayMicroseconds(50);
        in.eye_adc_on = static_cast<uint16_t>(analogRead(kPinEyeRx));
    } else {
        in.eye_ball_raw = read_active(kPinEyeRx, !kEyeBlockedHigh);
    }

    in.tourney_lock = read_active(kPinTourneyLock, kTourneyLockActiveLow);
    in.power_button = read_active(kPinPowerBtn, kPowerBtnActiveLow);

    const uint32_t batt_pin_mv = analogReadMilliVolts(kPinBattAdc);
    const uint32_t rail_mv = static_cast<uint32_t>(batt_pin_mv * kBattDividerRatio);
    in.battery_mv = (rail_mv > 65535U) ? 65535U : static_cast<uint16_t>(rail_mv);
    return in;
}

void Esp32BoardHal::force_solenoid_off() {
    // CRITICAL (ESP32 Arduino v3/v4 periman): do NOT call digitalWrite() on an
    // LEDC-attached pin, as periman detaches LEDC and disables all future shots!
    ledcWrite(kPinSolenoid, 0);
    last_solenoid_active_ = false;
    last_pwm_pct_ = 0U;
    emergency_cutoff_fired_ = false;
}

void Esp32BoardHal::apply_outputs(const HardwareOutputs& out) {
    auto* off_handle = static_cast<esp_timer_handle_t>(off_timer_);

    if (emergency_cutoff_fired_) {
        force_solenoid_off();
    }

    if (out.solenoid_active) {
        if (!last_solenoid_active_ || out.solenoid_pwm_pct != last_pwm_pct_) {
            ledcWrite(kPinSolenoid, duty_pct_to_u8(out.solenoid_pwm_pct));
            last_pwm_pct_ = out.solenoid_pwm_pct;
        }
        if (!last_solenoid_active_ && off_handle != nullptr && out.solenoid_remaining_us > 0ULL) {
            esp_timer_stop(off_handle);
            // Hardware backup cutoff ensures coil cannot stick on even if loop stalls.
            esp_timer_start_once(off_handle, out.solenoid_remaining_us + 200ULL);
        }
        last_solenoid_active_ = true;
    } else if (last_solenoid_active_) {
        if (off_handle != nullptr) {
            esp_timer_stop(off_handle);
        }
        force_solenoid_off();
    }

    if (eye_hw_ == EyeHardwareType::BreakBeamDigital) {
        digitalWrite(kPinEyeTx, out.eye_tx_enable ? HIGH : LOW);
    } else if (!out.eye_tx_enable) {
        digitalWrite(kPinEyeTx, LOW);
    }

    // Status LED rendering
    const uint64_t ms = static_cast<uint64_t>(esp_timer_get_time()) / 1000ULL;
    bool blink_on = true;
    if (out.led_pattern == LedPattern::Off) {
        blink_on = false;
    } else if (out.led_pattern == LedPattern::SlowBlink) {
        blink_on = ((ms / 250ULL) % 2ULL) == 0ULL;
    } else if (out.led_pattern == LedPattern::FastBlink) {
        blink_on = ((ms / 65ULL) % 2ULL) == 0ULL;
    }

#if defined(KINETIC_BOARD_DEVKITC6)
    digitalWrite(kPinLedR, (blink_on && out.led_r > 32U) ? HIGH : LOW);
    digitalWrite(kPinLedG, (blink_on && out.led_g > 32U) ? HIGH : LOW);
    digitalWrite(kPinLedB, (blink_on && out.led_b > 32U) ? HIGH : LOW);
#else
    const bool any_color = (out.led_r > 32U) || (out.led_g > 32U) || (out.led_b > 32U);
    digitalWrite(kPinLedStatus, (blink_on && any_color) ? LOW : HIGH);
#endif
}

void Esp32BoardHal::enter_deep_sleep() {
    auto* off_handle = static_cast<esp_timer_handle_t>(off_timer_);
    if (off_handle != nullptr) {
        esp_timer_stop(off_handle);
    }
    force_solenoid_off();
    digitalWrite(kPinEyeTx, LOW);
#if !defined(KINETIC_BOARD_DEVKITC6)
    digitalWrite(kPinLedStatus, HIGH);
#endif
    // Wait for power button release before entering sleep so wake doesn't re-trigger immediately.
    while (read_active(kPinPowerBtn, kPowerBtnActiveLow)) {
        delay(10);
    }
    // ESP32-C6 deep sleep only supports EXT1 GPIO wakeup on LP GPIOs (GPIO0..GPIO7).
    if constexpr (kPinPowerBtn >= 0 && kPinPowerBtn <= 7) {
        esp_sleep_enable_ext1_wakeup_io(1ULL << kPinPowerBtn, ESP_EXT1_WAKEUP_ANY_LOW);
        esp_deep_sleep_start();
    } else {
        // Fallback to light sleep when POWER_BTN is routed to an HP GPIO (e.g. XIAO D8/GPIO19).
        gpio_wakeup_enable(static_cast<gpio_num_t>(kPinPowerBtn), GPIO_INTR_LOW_LEVEL);
        esp_sleep_enable_gpio_wakeup();
        esp_light_sleep_start();
        // Wait for wake button release before handing control back to main loop.
        while (read_active(kPinPowerBtn, kPowerBtnActiveLow)) {
            delay(10);
        }
    }
}

bool Esp32NvsStorage::load_config(ConfigBlob& out_blob) {
    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, true)) {
        return false;
    }
    const size_t len = prefs.getBytesLength(kNvsConfigKey);
    if (len != sizeof(ConfigBlob)) {
        prefs.end();
        return false;
    }
    const size_t read = prefs.getBytes(kNvsConfigKey, &out_blob, sizeof(ConfigBlob));
    prefs.end();
    return read == sizeof(ConfigBlob);
}

bool Esp32NvsStorage::save_config(const ConfigBlob& blob) {
    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, false)) {
        return false;
    }
    const size_t written = prefs.putBytes(kNvsConfigKey, &blob, sizeof(ConfigBlob));
    prefs.end();
    return written == sizeof(ConfigBlob);
}

}  // namespace kinetic::esp32
