#include <vector>

#include "kinetic/fire_mode.hpp"
#include "test_framework.hpp"

using namespace kinetic;

KINETIC_TEST(nxl_bps_ceiling_math_never_exceeds_10_5_bps) {
    const DurationUs p105 = bps_tenths_to_period_us(105);
    CHECK_EQ(p105, 95239ULL);
    // 10 shots * 95,239 us = 952,390 us -> 10.4999 BPS (strictly <= 10.500 BPS)
    CHECK(10000000ULL / p105 <= 105ULL);

    const DurationUs p102 = bps_tenths_to_period_us(102);
    CHECK_EQ(p102, 98040ULL);
}

KINETIC_TEST(nxl_requires_three_semi_shots_and_5bps_kickin_sustain_no_trailing_shots) {
    MarkerProfile cfg = make_default_profile(0);  // NXL 10.2 BPS
    CHECK_EQ(static_cast<uint8_t>(cfg.fire_mode), static_cast<uint8_t>(FireMode::Nxl));

    FireModeEngine fm;
    fm.reset();

    // 3 slow pulls (300 ms apart < 5.0 BPS): must NEVER ramp
    std::vector<TimestampUs> slow_pulls = {0ULL, 300000ULL, 600000ULL, 900000ULL};
    for (TimestampUs p : slow_pulls) {
        const FireDecision d =
            fm.update(p, TriggerEvent::PullEdge, true, true, true, true, false, cfg);
        CHECK(d.request_shot);
        CHECK(!fm.is_ramping());
    }

    // Now simulate fast 6.25 BPS pulls (160 ms apart) starting at 2,000,000 us:
    // Pull 1 @ 2.00s -> Semi
    // Pull 2 @ 2.16s -> Semi
    // Pull 3 @ 2.32s -> Semi
    // Pull 4 @ 2.48s -> Ramp activates! Last pull at 2.48s, sustain expires at > 2.68s
    fm.reset();
    std::vector<TimestampUs> shots;
    const std::vector<TimestampUs> pulls = {2000000ULL, 2160000ULL, 2320000ULL, 2480000ULL};
    size_t pull_idx = 0;

    for (TimestampUs t = 2000000ULL; t <= 3000000ULL; t += 100ULL) {
        TriggerEvent ev = TriggerEvent::None;
        if (pull_idx < pulls.size() && t == pulls[pull_idx]) {
            ev = TriggerEvent::PullEdge;
            ++pull_idx;
        }
        const FireDecision d =
            fm.update(t, ev, false, true, true, true, false, cfg);
        if (d.request_shot) {
            shots.push_back(t);
        }
        // Check exact transitions
        if (t == 2000000ULL || t == 2160000ULL || t == 2320000ULL) {
            CHECK(!fm.is_ramping());
        }
        if (t == 2480000ULL) {
            CHECK(fm.is_ramping());
        }
        if (t == 2680100ULL) {
            // > 200 ms after last pull (2.48s) -> MUST have dropped out of ramp
            CHECK(!fm.is_ramping());
        }
    }

    // Shots fired:
    // 2.0000s (pull 1), 2.1600s (pull 2), 2.3200s (pull 3), 2.4800s (pull 4),
    // 2.57804s (ramp @ +98.04ms), 2.67608s (ramp @ +196.08ms <= 200ms).
    // Next slot 2.77412s is AFTER 2.68s sustain cutoff -> ZERO trailing shots!
    CHECK_EQ(shots.size(), 6U);
    CHECK_EQ(shots[0], 2000000ULL);
    CHECK_EQ(shots[1], 2160000ULL);
    CHECK_EQ(shots[2], 2320000ULL);
    CHECK_EQ(shots[3], 2480000ULL);
    for (size_t i = 1; i < shots.size(); ++i) {
        CHECK(shots[i] - shots[i - 1] >= kNxlLegalFloorUs);
        CHECK(shots[i] - shots[i - 1] >= bps_tenths_to_period_us(102));
    }
    CHECK(shots.back() <= 2680000ULL);
}

KINETIC_TEST(nxl_kickin_boundary_200ms_vs_201ms_and_fast_sweep) {
    MarkerProfile cfg = make_default_profile(0);
    cfg.rof_cap_eyes_on_tenths = 105;  // max legal 10.5 BPS

    // Boundary: 201 ms gap on 4th pull must NOT activate ramp
    FireModeEngine fm;
    fm.reset();
    fm.update(1000000ULL, TriggerEvent::PullEdge, true, true, true, true, false, cfg);
    fm.update(1150000ULL, TriggerEvent::PullEdge, true, true, true, true, false, cfg);
    fm.update(1300000ULL, TriggerEvent::PullEdge, true, true, true, true, false, cfg);
    fm.update(1501000ULL, TriggerEvent::PullEdge, true, true, true, true, false, cfg);
    CHECK(!fm.is_ramping());

    // Exact 200 ms gap on 4th pull DOES activate ramp
    fm.reset();
    fm.update(1000000ULL, TriggerEvent::PullEdge, true, true, true, true, false, cfg);
    fm.update(1200000ULL, TriggerEvent::PullEdge, true, true, true, true, false, cfg);
    fm.update(1400000ULL, TriggerEvent::PullEdge, true, true, true, true, false, cfg);
    fm.update(1600000ULL, TriggerEvent::PullEdge, true, true, true, true, false, cfg);
    CHECK(fm.is_ramping());

    // Multi-cadence sweep (6, 8, 12, 18 BPS pulls): never violate 95,239 us floor
    for (uint32_t period_ms : {166U, 125U, 83U, 55U}) {
        fm.reset();
        std::vector<TimestampUs> shots;
        const DurationUs pull_period_us = static_cast<DurationUs>(period_ms) * 1000ULL;
        TimestampUs next_pull = 100000ULL;
        for (TimestampUs t = 100000ULL; t <= 1500000ULL; t += 100ULL) {
            TriggerEvent ev = TriggerEvent::None;
            if (t <= 1000000ULL && t == next_pull) {
                ev = TriggerEvent::PullEdge;
                next_pull += pull_period_us;
            }
            const FireDecision d = fm.update(t, ev, false, true, true, true, false, cfg);
            if (d.request_shot) {
                shots.push_back(t);
            }
        }
        CHECK(shots.size() >= 5U);
        for (size_t i = 1; i < shots.size(); ++i) {
            CHECK(shots[i] - shots[i - 1] >= kNxlLegalFloorUs);
        }
        // No shots after last pull + 200 ms
        CHECK(shots.back() <= 1000000ULL + kNxlPullWindowUs);
    }
}

KINETIC_TEST(mech_and_dryfire_and_burst_and_response_modes) {
    MarkerProfile cfg = make_default_profile(0);

    // Mech mode: counts trigger pulls, NEVER requests solenoid
    cfg.fire_mode = FireMode::Mech;
    FireModeEngine fm;
    fm.reset();
    FireDecision dm = fm.update(10000ULL, TriggerEvent::PullEdge, true, true, true, true, false, cfg);
    CHECK(!dm.request_shot);
    CHECK(dm.mech_shot_counted);

    // DryFire mode: fires when breech empty, blocks when ball present
    cfg.fire_mode = FireMode::DryFire;
    fm.reset();
    FireDecision df_empty =
        fm.update(10000ULL, TriggerEvent::PullEdge, true, true, true, false, false, cfg);
    CHECK(df_empty.request_shot);
    FireDecision df_ball =
        fm.update(200000ULL, TriggerEvent::PullEdge, true, true, true, true, false, cfg);
    CHECK(!df_ball.request_shot);

    // Response mode: fires on pull AND release
    cfg.fire_mode = FireMode::Response;
    cfg.rof_cap_eyes_on_tenths = 0;  // uncapped
    fm.reset();
    CHECK(fm.update(10000ULL, TriggerEvent::PullEdge, true, true, true, true, false, cfg).request_shot);
    CHECK(fm.update(50000ULL, TriggerEvent::ReleaseEdge, false, true, true, true, false, cfg).request_shot);

    // Burst mode (3 shots per pull)
    cfg.fire_mode = FireMode::Burst;
    cfg.burst_count = 3;
    cfg.rof_cap_eyes_on_tenths = 100;  // 10.0 BPS (100 ms)
    fm.reset();
    int burst_shots = 0;
    for (TimestampUs t = 0ULL; t <= 400000ULL; t += 1000ULL) {
        const TriggerEvent ev = (t == 10000ULL) ? TriggerEvent::PullEdge : TriggerEvent::None;
        if (fm.update(t, ev, false, true, true, true, false, cfg).request_shot) {
            ++burst_shots;
        }
    }
    CHECK_EQ(burst_shots, 3);
}
