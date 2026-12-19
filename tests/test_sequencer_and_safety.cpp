#include "kinetic/sequencer.hpp"
#include "test_framework.hpp"

using namespace kinetic;

KINETIC_TEST(sequencer_exact_dwell_fsdo_and_safety_clamp) {
    MarkerProfile cfg = make_default_profile(0);
    cfg.dwell_tenths_ms = 105;       // 10.5 ms
    cfg.fsdo_dwell_tenths_ms = 25;   // +2.5 ms FSDO -> 13.0 ms first shot
    cfg.fsdo_idle_sec = 15;
    cfg.loader_delay_tenths_ms = 0;
    cfg.peak_hold_enable = false;

    PneumaticSequencer seq;
    seq.reset();
    bool clamped = false;

    // Shot 1 (never fired before): 10.5 + 2.5 = 13.0 ms = 13,000 us
    CHECK(seq.start_shot(100000ULL, 0ULL, false, cfg, clamped));
    CHECK(!clamped);
    CHECK(seq.last_shot_used_fsdo());
    CHECK_EQ(seq.last_dwell_us(), 13000ULL);
    CHECK(seq.solenoid_active());

    seq.update(112900ULL, cfg);
    CHECK(seq.solenoid_active());
    seq.update(113000ULL, cfg);
    CHECK(!seq.solenoid_active());
    CHECK(!seq.is_busy());

    // Shot 2 (only 100 ms idle < 15 s): normal 10.5 ms dwell
    CHECK(seq.start_shot(213000ULL, 100000ULL, true, cfg, clamped));
    CHECK(!seq.last_shot_used_fsdo());
    CHECK_EQ(seq.last_dwell_us(), 10500ULL);
    seq.update(223500ULL, cfg);
    CHECK(!seq.solenoid_active());

    // Shot 3 (16 s idle >= 15 s): FSDO applies again
    CHECK(seq.start_shot(16223500ULL, 16000000ULL, true, cfg, clamped));
    CHECK(seq.last_shot_used_fsdo());
    CHECK_EQ(seq.last_dwell_us(), 13000ULL);
    seq.force_off();
    CHECK(!seq.is_busy());

    // Hard safety clamp test: dwell 30.0 ms + FSDO 10.0 ms = 40.0 ms -> clamped to 35.0 ms!
    cfg.dwell_tenths_ms = 300;
    cfg.fsdo_dwell_tenths_ms = 100;
    CHECK(seq.start_shot(20000000ULL, 0ULL, false, cfg, clamped));
    CHECK(clamped);
    CHECK_EQ(seq.last_dwell_us(), kMaxSafeDwellUs);
}

KINETIC_TEST(sequencer_loader_delay_and_peak_hold_pwm) {
    MarkerProfile cfg = make_default_profile(0);
    cfg.dwell_tenths_ms = 100;       // 10.0 ms
    cfg.fsdo_dwell_tenths_ms = 0;
    cfg.loader_delay_tenths_ms = 30; // 3.0 ms loader delay
    cfg.peak_hold_enable = true;
    cfg.peak_time_tenths_ms = 20;    // 2.0 ms @ 100%
    cfg.hold_duty_pct = 45;          // 45% hold

    PneumaticSequencer seq;
    seq.reset();
    bool clamped = false;

    CHECK(seq.start_shot(0ULL, 0ULL, true, cfg, clamped));
    // During loader delay (0..2.9 ms): busy, solenoid OFF
    CHECK(seq.is_busy());
    CHECK(!seq.solenoid_active());
    seq.update(2900ULL, cfg);
    CHECK(!seq.solenoid_active());

    // At 3.0 ms: solenoid turns ON at 100%
    seq.update(3000ULL, cfg);
    CHECK(seq.solenoid_active());
    CHECK_EQ(seq.solenoid_pwm_pct(), 100U);

    // At 5.0 ms (2.0 ms into dwell): drops to 45% hold duty
    seq.update(5000ULL, cfg);
    CHECK(seq.solenoid_active());
    CHECK_EQ(seq.solenoid_pwm_pct(), 45U);

    // At 13.0 ms (10.0 ms dwell complete): OFF
    seq.update(13000ULL, cfg);
    CHECK(!seq.solenoid_active());
    CHECK(!seq.is_busy());
    CHECK_EQ(seq.solenoid_pwm_pct(), 0U);
}
