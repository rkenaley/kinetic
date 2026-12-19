#include "buzzer.hpp"

#include <Arduino.h>

namespace kinetic::esp32 {

namespace {

constexpr uint8_t kBuzzerPwmResBits = 8U;
constexpr uint32_t kBuzzerDefaultFreqHz = 2000U;

}  // namespace

void BuzzerPlayer::init(int pin) {
    pin_ = pin;
    active_ = false;
    if (pin_ >= 0) {
        ledcAttach(pin_, kBuzzerDefaultFreqHz, kBuzzerPwmResBits);
        ledcWrite(pin_, 0);
    }
}

void BuzzerPlayer::play(BuzzerCue cue, TimestampUs now_us) {
    if (pin_ < 0) {
        return;
    }
    static constexpr Step kBoot[] = {{1800, 55}, {0, 25}, {2400, 70}};
    static constexpr Step kLockOn[] = {{1400, 60}, {0, 25}, {900, 85}};
    static constexpr Step kLockOff[] = {{1200, 50}, {0, 20}, {1800, 50}, {0, 20}, {2400, 65}};
    static constexpr Step kEyeFault[] = {{950, 90}, {0, 50}, {950, 90}};
    static constexpr Step kBrownout[] = {{600, 120}, {0, 60}, {600, 120}, {0, 60}, {600, 160}};
    static constexpr Step kSaved[] = {{2600, 35}};
    static constexpr Step kSleep[] = {{1600, 70}, {0, 20}, {1100, 70}, {0, 20}, {700, 100}};

    switch (cue) {
        case BuzzerCue::Boot:
            steps_ = kBoot;
            step_count_ = sizeof(kBoot) / sizeof(kBoot[0]);
            break;
        case BuzzerCue::LockOn:
            steps_ = kLockOn;
            step_count_ = sizeof(kLockOn) / sizeof(kLockOn[0]);
            break;
        case BuzzerCue::LockOff:
            steps_ = kLockOff;
            step_count_ = sizeof(kLockOff) / sizeof(kLockOff[0]);
            break;
        case BuzzerCue::EyeFault:
            steps_ = kEyeFault;
            step_count_ = sizeof(kEyeFault) / sizeof(kEyeFault[0]);
            break;
        case BuzzerCue::Brownout:
            steps_ = kBrownout;
            step_count_ = sizeof(kBrownout) / sizeof(kBrownout[0]);
            break;
        case BuzzerCue::ConfigSaved:
            steps_ = kSaved;
            step_count_ = sizeof(kSaved) / sizeof(kSaved[0]);
            break;
        case BuzzerCue::Sleep:
            steps_ = kSleep;
            step_count_ = sizeof(kSleep) / sizeof(kSleep[0]);
            break;
    }

    step_idx_ = 0U;
    active_ = true;
    const uint16_t freq = steps_[0].freq_hz;
    ledcWriteTone(pin_, freq);
    step_end_us_ = now_us + static_cast<TimestampUs>(steps_[0].duration_ms) * 1000ULL;
}

void BuzzerPlayer::update(TimestampUs now_us) {
    if (!active_ || pin_ < 0 || now_us < step_end_us_) {
        return;
    }
    ++step_idx_;
    if (step_idx_ >= step_count_) {
        silence();
        return;
    }
    const Step& s = steps_[step_idx_];
    if (s.freq_hz == 0U) {
        ledcWrite(pin_, 0);
    } else {
        ledcWriteTone(pin_, s.freq_hz);
    }
    step_end_us_ = now_us + static_cast<TimestampUs>(s.duration_ms) * 1000ULL;
}

void BuzzerPlayer::silence() {
    active_ = false;
    steps_ = nullptr;
    step_count_ = 0U;
    step_idx_ = 0U;
    if (pin_ >= 0) {
        ledcWrite(pin_, 0);
    }
}

}  // namespace kinetic::esp32
