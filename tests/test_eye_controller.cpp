#include "kinetic/eye_controller.hpp"
#include "test_framework.hpp"

using namespace kinetic;

KINETIC_TEST(eye_empty_and_bip_filters_with_rollback_guard) {
    MarkerProfile cfg = make_default_profile(0);
    cfg.empty_time_tenths_ms = 30;  // 3.0 ms
    cfg.bip_delay_tenths_ms = 20;   // 2.0 ms
    cfg.eye_timeout_ms = 125;

    EyeController eyes;
    eyes.reset(cfg);
    FaultCode fc = FaultCode::None;

    // Shot fires at t=0 -> must wait for beam clear >= 3.0 ms
    eyes.notify_shot_fired(0ULL, cfg);
    CHECK(!eyes.is_ball_ready(cfg));

    // Brief 1.0 ms slotted-bolt clear glitch at 2..3 ms -> must NOT clear
    eyes.update(2000ULL, false, 0, 0, cfg, fc);
    eyes.update(3000ULL, false, 0, 0, cfg, fc);
    eyes.update(3200ULL, true, 0, 0, cfg, fc);
    CHECK_EQ(static_cast<uint8_t>(eyes.cycle_state()),
             static_cast<uint8_t>(EyeController::CycleState::PostShotWaitBoltClear));

    // Clean bolt clear for 3.0 ms (5..8 ms)
    eyes.update(5000ULL, false, 0, 0, cfg, fc);
    eyes.update(8000ULL, false, 0, 0, cfg, fc);
    CHECK_EQ(static_cast<uint8_t>(eyes.cycle_state()),
             static_cast<uint8_t>(EyeController::CycleState::WaitingForBall));

    // Ball enters for 1.5 ms then bounces, then settles for 2.0 ms
    eyes.update(10000ULL, true, 0, 0, cfg, fc);
    eyes.update(11500ULL, true, 0, 0, cfg, fc);
    CHECK(!eyes.is_ball_ready(cfg));
    eyes.update(12000ULL, true, 0, 0, cfg, fc);
    CHECK(eyes.is_ball_ready(cfg));

    // Ball rollback (beam clears for >= 3.0 ms) -> drops out of BallReady
    eyes.update(20000ULL, false, 0, 0, cfg, fc);
    eyes.update(23000ULL, false, 0, 0, cfg, fc);
    CHECK(!eyes.is_ball_ready(cfg));
}

KINETIC_TEST(eye_three_strike_fault_and_auto_recovery) {
    MarkerProfile cfg = make_default_profile(0);
    cfg.eye_timeout_ms = 100;
    cfg.eye_fault_strikes = 3;
    cfg.empty_time_tenths_ms = 30;
    cfg.bip_delay_tenths_ms = 20;

    EyeController eyes;
    eyes.reset(cfg);
    FaultCode fc = FaultCode::None;

    // Simulate 3 stuck-blocked timeouts with continuous polling (must NOT self-clear without a bolt-clear!)
    for (int i = 1; i <= 3; ++i) {
        const TimestampUs base = static_cast<TimestampUs>(i) * 200000ULL;
        eyes.notify_shot_fired(base, cfg);
        eyes.update(base + 100000ULL, true, 0, 0, cfg, fc);
        CHECK_EQ(static_cast<uint8_t>(fc), static_cast<uint8_t>(FaultCode::EyeStuckBlocked));
        eyes.update(base + 103000ULL, true, 0, 0, cfg, fc);
        eyes.update(base + 106000ULL, true, 0, 0, cfg, fc);
        CHECK_EQ(eyes.strike_count(), static_cast<uint8_t>(i));
    }
    CHECK_EQ(static_cast<uint8_t>(eyes.health(cfg)), static_cast<uint8_t>(EyeHealth::Fault));
    CHECK(eyes.can_fire(cfg));  // fallback lets marker keep firing at eyes-off ROF cap

    // Recover automatically on next clean bolt-clear + ball-ready cycle
    eyes.notify_shot_fired(800000ULL, cfg);
    eyes.update(805000ULL, false, 0, 0, cfg, fc);
    eyes.update(808000ULL, false, 0, 0, cfg, fc);
    eyes.update(810000ULL, true, 0, 0, cfg, fc);
    eyes.update(812000ULL, true, 0, 0, cfg, fc);
    CHECK(eyes.is_ball_ready(cfg));
    CHECK_EQ(static_cast<uint8_t>(eyes.health(cfg)), static_cast<uint8_t>(EyeHealth::Good));
    CHECK_EQ(eyes.strike_count(), 0U);
}

KINETIC_TEST(eye_reflective_analog_ambient_cancellation) {
    MarkerProfile cfg = make_default_profile(0);
    cfg.eye_hardware = EyeHardwareType::ReflectiveAnalog;
    cfg.eye_ambient_cancel = true;
    cfg.eye_adc_threshold = 500;
    cfg.bip_delay_tenths_ms = 20;

    EyeController eyes;
    eyes.reset(cfg);
    FaultCode fc = FaultCode::None;

    // Bright sunlight (adc_off = 2200) + empty breech (adc_on = 2300) -> delta = 100 < 500
    eyes.update(0ULL, false, 2300, 2200, cfg, fc);
    eyes.update(3000ULL, false, 2300, 2200, cfg, fc);
    CHECK(!eyes.is_ball_ready(cfg));
    CHECK_EQ(eyes.last_signal_delta(), 100);

    // Ball enters (adc_on = 3000, adc_off = 2200) -> delta = 800 >= 500
    eyes.update(10000ULL, false, 3000, 2200, cfg, fc);
    eyes.update(12000ULL, false, 3000, 2200, cfg, fc);
    CHECK(eyes.is_ball_ready(cfg));
    CHECK_EQ(eyes.last_signal_delta(), 800);
}
