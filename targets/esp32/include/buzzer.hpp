#pragma once

#include <cstdint>

#include "kinetic/types.hpp"

namespace kinetic::esp32 {

enum class BuzzerCue : uint8_t {
    Boot = 0,
    LockOn = 1,
    LockOff = 2,
    EyeFault = 3,
    Brownout = 4,
    ConfigSaved = 5,
    Sleep = 6,
};

/// Non-blocking passive piezo buzzer cue driver (zero delay() calls).
class BuzzerPlayer {
public:
    void init(int pin);
    void play(BuzzerCue cue, TimestampUs now_us);
    void update(TimestampUs now_us);
    void silence();
    bool is_playing() const { return active_; }

private:
    struct Step {
        uint16_t freq_hz;
        uint16_t duration_ms;
    };

    int pin_ = -1;
    bool active_ = false;
    const Step* steps_ = nullptr;
    uint8_t step_count_ = 0U;
    uint8_t step_idx_ = 0U;
    TimestampUs step_end_us_ = 0ULL;
};

}  // namespace kinetic::esp32
