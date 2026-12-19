#include <cstring>
#include <vector>

#include "kinetic/board_engine.hpp"
#include "test_framework.hpp"

using namespace kinetic;

KINETIC_TEST(board_integration_nxl_full_match_string_and_brownout_safety) {
    BoardEngine eng;
    eng.init(0ULL);

    std::vector<TimestampUs> shots;
    bool prev_sol = false;

    // Simulate 10 pulls @ 6.25 BPS (160 ms period, 20 ms hold) with tourney_lock=true
    for (TimestampUs t = 0ULL; t <= 2000000ULL; t += 500ULL) {
        HardwareInputs in{};
        in.tourney_lock = true;
        in.battery_mv = 3900U;
        in.eye_ball_raw = true;

        if (t >= 100000ULL && t < 1650000ULL) {
            in.trigger_raw = (((t - 100000ULL) % 160000ULL) < 20000ULL);
        }
        // Simulate 4..10 ms bolt-clear window after each shot
        if (!shots.empty() && (t - shots.back() >= 3000ULL) && (t - shots.back() < 10000ULL)) {
            in.eye_ball_raw = false;
        }

        const HardwareOutputs out = eng.tick(t, in);
        if (out.solenoid_active && !prev_sol) {
            shots.push_back(t);
        }
        prev_sol = out.solenoid_active;
    }

    CHECK(shots.size() >= 10U);
    for (size_t i = 1; i < shots.size(); ++i) {
        CHECK(shots[i] - shots[i - 1] >= kNxlLegalFloorUs);
    }

    // Brownout test: battery drops to 2900 mV (< 3200 mV) mid-dwell -> immediate solenoid cut
    HardwareInputs brown_in{};
    brown_in.eye_ball_raw = true;
    brown_in.battery_mv = 2900U;
    brown_in.trigger_raw = true;
    const HardwareOutputs brown_out = eng.tick(2005000ULL, brown_in);
    CHECK(!brown_out.solenoid_active);
    CHECK(eng.is_brownout());
    CHECK_EQ(static_cast<uint8_t>(eng.telemetry().last_fault()),
             static_cast<uint8_t>(FaultCode::Brownout));
}

KINETIC_TEST(board_integration_force_shot_and_eye_toggle_holds) {
    BoardEngine eng;
    eng.init(0ULL);
    eng.config().set_param("fire_mode", static_cast<uint32_t>(FireMode::Semi), false);
    eng.config().set_param("force_shot_hold_ms", 500U, false);
    eng.config().set_param("eye_toggle_hold_ms", 2000U, false);

    uint32_t shots_fired = 0U;
    bool prev_sol = false;

    // Hold trigger continuously for 2.2 s with empty breech (eye_ball_raw = false):
    // Expect 1 Force Shot around t = 500 ms, and manual Eye Disable around t = 2000 ms
    for (TimestampUs t = 0ULL; t <= 2200000ULL; t += 1000ULL) {
        HardwareInputs in{};
        in.eye_ball_raw = false;
        in.trigger_raw = (t >= 10000ULL);
        const HardwareOutputs out = eng.tick(t, in);
        if (out.solenoid_active && !prev_sol) {
            ++shots_fired;
        }
        prev_sol = out.solenoid_active;
    }

    CHECK_EQ(shots_fired, 1U);
    CHECK(eng.eyes().is_manually_disabled());

    // Protocol reports disabled eye health
    char resp[512]{};
    eng.handle_command(2200000ULL, "GET TELEM", resp, sizeof(resp));
    CHECK(std::strstr(resp, "\"eye_health\":0") != nullptr);
}
