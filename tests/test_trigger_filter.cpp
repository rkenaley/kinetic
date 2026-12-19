#include "kinetic/trigger_filter.hpp"
#include "test_framework.hpp"

using namespace kinetic;

KINETIC_TEST(trigger_rejects_short_contact_bounce) {
    TriggerFilter tf;
    tf.reset();
    MarkerProfile cfg = make_default_profile(0);
    cfg.pull_time_tenths_ms = 20;     // 2.0 ms
    cfg.release_time_tenths_ms = 20;  // 2.0 ms
    cfg.debounce_tenths_ms = 50;      // 5.0 ms

    // Initialize released at t=0
    CHECK_EQ(static_cast<uint8_t>(tf.update(0ULL, false, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::None));

    // 1.5 ms glitch (< 2.0 ms PULL_TM) -> must NOT fire
    CHECK_EQ(static_cast<uint8_t>(tf.update(10000ULL, true, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::None));
    CHECK_EQ(static_cast<uint8_t>(tf.update(11500ULL, true, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::None));
    CHECK_EQ(static_cast<uint8_t>(tf.update(11600ULL, false, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::None));
    CHECK(!tf.is_pulled());

    // Valid pull held >= 2.0 ms
    CHECK_EQ(static_cast<uint8_t>(tf.update(20000ULL, true, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::None));
    CHECK_EQ(static_cast<uint8_t>(tf.update(21900ULL, true, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::None));
    CHECK_EQ(static_cast<uint8_t>(tf.update(22000ULL, true, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::PullEdge));
    CHECK(tf.is_pulled());
}

KINETIC_TEST(trigger_adaptive_slow_debounce_and_fast_release) {
    TriggerFilter tf;
    tf.reset();
    MarkerProfile cfg = make_default_profile(0);
    cfg.pull_time_tenths_ms = 10;        // 1.0 ms
    cfg.release_time_tenths_ms = 10;     // 1.0 ms
    cfg.debounce_tenths_ms = 10;         // 1.0 ms
    cfg.slow_pull_extra_tenths_ms = 50;  // +5.0 ms on slow cadence (>250 ms)

    tf.update(0ULL, false, 0, cfg);

    // Pull #1 at t=10 ms (first pull -> slow cadence -> requires 1 + 5 = 6 ms release)
    tf.update(10000ULL, true, 0, cfg);
    CHECK_EQ(static_cast<uint8_t>(tf.update(11000ULL, true, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::PullEdge));

    // Release at 20 ms -> after 2 ms (22 ms) still held due to slow_pull_extra_ms!
    tf.update(20000ULL, false, 0, cfg);
    CHECK_EQ(static_cast<uint8_t>(tf.update(22000ULL, false, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::None));
    CHECK(tf.is_pulled());
    CHECK_EQ(static_cast<uint8_t>(tf.update(26000ULL, false, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::ReleaseEdge));
    CHECK(!tf.is_pulled());

    // Pull #2 fast at 120 ms (109 ms after pull #1 < 250 ms -> fast cadence -> only 1.0 ms release)
    tf.update(120000ULL, true, 0, cfg);
    CHECK_EQ(static_cast<uint8_t>(tf.update(121000ULL, true, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::PullEdge));
    tf.update(130000ULL, false, 0, cfg);
    CHECK_EQ(static_cast<uint8_t>(tf.update(131000ULL, false, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::ReleaseEdge));
}

KINETIC_TEST(trigger_cycle_inhibit_suppresses_recoil_kick) {
    TriggerFilter tf;
    tf.reset();
    MarkerProfile cfg = make_default_profile(0);
    cfg.pull_time_tenths_ms = 10;
    cfg.release_time_tenths_ms = 10;
    cfg.debounce_tenths_ms = 10;
    cfg.slow_pull_extra_tenths_ms = 0;
    cfg.cycle_inhibit_ms = 15;  // 15 ms after 10 ms dwell = 25 ms blanking

    tf.update(0ULL, false, 0, cfg);
    tf.update(10000ULL, true, 0, cfg);
    CHECK_EQ(static_cast<uint8_t>(tf.update(11000ULL, true, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::PullEdge));

    tf.notify_shot_fired(11000ULL, 10000ULL, cfg);  // inhibited until 36,000 us
    CHECK(tf.is_inhibited(30000ULL));

    // Release cleanly at 15 ms
    tf.update(15000ULL, false, 0, cfg);
    CHECK_EQ(static_cast<uint8_t>(tf.update(16000ULL, false, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::ReleaseEdge));

    // Recoil bounce at 25..28 ms (< 36 ms inhibit) must be ignored
    tf.update(25000ULL, true, 0, cfg);
    CHECK_EQ(static_cast<uint8_t>(tf.update(28000ULL, true, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::None));
    CHECK(!tf.is_pulled());
    tf.update(29000ULL, false, 0, cfg);

    // Pull after 36 ms works normally
    tf.update(40000ULL, true, 0, cfg);
    CHECK_EQ(static_cast<uint8_t>(tf.update(41000ULL, true, 0, cfg)),
             static_cast<uint8_t>(TriggerEvent::PullEdge));
}

KINETIC_TEST(trigger_hall_analog_schmitt_hysteresis) {
    TriggerFilter tf;
    tf.reset();
    MarkerProfile cfg = make_default_profile(0);
    cfg.trigger_type = TriggerInputType::HallAnalog;
    cfg.hall_pull_threshold = 2500;
    cfg.hall_release_threshold = 1800;
    cfg.pull_time_tenths_ms = 10;
    cfg.release_time_tenths_ms = 10;
    cfg.debounce_tenths_ms = 10;
    cfg.slow_pull_extra_tenths_ms = 0;

    tf.update(0ULL, false, 1200, cfg);
    // Rising past 2500 pulls; dipping to 2100 (between thresholds) must NOT release
    tf.update(10000ULL, false, 2600, cfg);
    CHECK_EQ(static_cast<uint8_t>(tf.update(11000ULL, false, 2600, cfg)),
             static_cast<uint8_t>(TriggerEvent::PullEdge));
    tf.update(15000ULL, false, 2100, cfg);
    CHECK_EQ(static_cast<uint8_t>(tf.update(17000ULL, false, 2100, cfg)),
             static_cast<uint8_t>(TriggerEvent::None));
    CHECK(tf.is_pulled());

    // Dropping below 1800 releases
    tf.update(20000ULL, false, 1700, cfg);
    CHECK_EQ(static_cast<uint8_t>(tf.update(21000ULL, false, 1700, cfg)),
             static_cast<uint8_t>(TriggerEvent::ReleaseEdge));
    CHECK(!tf.is_pulled());
}
