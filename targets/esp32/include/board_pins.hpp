#pragma once

#include <cstdint>

namespace kinetic::esp32 {

// Pin map for Kinetic v1 single-solenoid open-bolt (3V/5V/6V SMC pilot solenoid;
// Variant A default: 3VDC S070B-R on 1S 3.7V LiPo with Peak-and-Hold PWM).
// Uses low-side N-MOSFET gate drive with external 10k pulldown + Schottky flyback diode.

#if defined(KINETIC_BOARD_DEVKITC6)
// ESP32-C6-DevKitC-1 (also used by Wokwi virtual simulation)
constexpr int kPinSolenoid = 4;     // PWM-capable MOSFET gate (active HIGH)
constexpr int kPinEyeTx = 5;        // IR emitter LED drive (via 100-220 ohm resistor)
constexpr int kPinEyeRx = 2;        // ADC1_CH2 — digital break-beam OR reflective analog
constexpr int kPinTrigger = 3;      // ADC1_CH3 + INT — microswitch, optical, or Hall analog
constexpr int kPinTourneyLock = 6;  // Active LOW (internal pull-up)
constexpr int kPinPowerBtn = 7;     // Active LOW (internal pull-up)
constexpr int kPinBattAdc = 0;      // ADC1_CH0 — 100k/100k divider for 1S LiPo (0..4.2V)
constexpr int kPinLedR = 18;        // Discrete RGB LED (or onboard status indicator)
constexpr int kPinLedG = 19;
constexpr int kPinLedB = 20;
constexpr int kPinBuzzer = 21;
constexpr int kPinI2cSda = 22;
constexpr int kPinI2cScl = 23;
#else
// Seeed Studio XIAO ESP32-C6 (21 x 17.8 mm, USB-C, BLE 5.3 + Wi-Fi 6, 1S LiPo charger)
// Physical mapping: D0=GPIO0, D1=GPIO1, D2=GPIO2, D3=GPIO21, D4=GPIO22, D5=GPIO23,
//                   D6=GPIO16 (UART0 TX - kept NC so ROM boot logs never glitch hardware!),
//                   D7=GPIO17, D8=GPIO19, D9=GPIO20, D10=GPIO18
constexpr int kPinBattAdc = 0;       // D0 (ADC1_CH0) — 100k/100k divider from 1S LiPo
constexpr int kPinEyeRx = 1;         // D1 (ADC1_CH1) — break-beam digital OR reflective analog
constexpr int kPinTrigger = 2;       // D2 (ADC1_CH2) — microswitch/optical/Hall trigger (active LOW)
constexpr int kPinBuzzer = 21;       // D3 — optional passive piezo buzzer (safe for <10us reset blip)
constexpr int kPinI2cSda = 22;       // D4 — optional 128x32 SSD1306 OLED SDA
constexpr int kPinI2cScl = 23;       // D5 — optional 128x32 SSD1306 OLED SCL
// D6 (GPIO16 / U0TXD) intentionally unused to prevent ROM bootloader TX glitch on solenoid/IO.
constexpr int kPinEyeTx = 17;        // D7 — pulsed IR emitter LED (via 150 ohm resistor)
constexpr int kPinPowerBtn = 19;     // D8 — power / menu button (active LOW)
constexpr int kPinSolenoid = 20;     // D9 (PWM/LEDC) — MOSFET gate (external 10k pulldown, zero boot log!)
constexpr int kPinTourneyLock = 18;  // D10 — recessed lock switch/jumper (active LOW)
constexpr int kPinLedStatus = 15;    // XIAO built-in user LED (active LOW)
#endif

// Active polarity configuration
constexpr bool kTriggerActiveLow = true;   // Microswitch pulls pin to GND when pulled
constexpr bool kEyeBlockedHigh = true;     // Pull-up phototransistor goes HIGH when beam blocked by ball
constexpr bool kTourneyLockActiveLow = true;
constexpr bool kPowerBtnActiveLow = true;

// Battery voltage divider scaling (100k / 100k = 2.0x)
constexpr float kBattDividerRatio = 2.0f;

// LEDC PWM settings for optional Peak-and-Hold solenoid drive (20 kHz = silent)
constexpr uint32_t kSolenoidPwmFreqHz = 20000U;
constexpr uint8_t kSolenoidPwmResBits = 8U;

// Nordic UART Service (NUS) UUIDs for zero-app-store Web Bluetooth compatibility
constexpr const char* kBleDeviceName = "Kinetic-PB";
constexpr const char* kBleServiceUuid = "6e400001-b5a3-f393-e0a9-e50e24dcca9e";
constexpr const char* kBleRxCharUuid = "6e400002-b5a3-f393-e0a9-e50e24dcca9e";  // Write / Write NR
constexpr const char* kBleTxCharUuid = "6e400003-b5a3-f393-e0a9-e50e24dcca9e";  // Notify

// Non-volatile storage namespace & key
constexpr const char* kNvsNamespace = "kinetic";
constexpr const char* kNvsConfigKey = "cfg_v1";

}  // namespace kinetic::esp32
