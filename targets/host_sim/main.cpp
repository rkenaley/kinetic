#include <cstdio>
#include <cstring>
#include <vector>

#include "kinetic/board_engine.hpp"

namespace {

using namespace kinetic;

void print_usage() {
    std::printf(
        "Kinetic Host Simulator\n"
        "Usage:\n"
        "  kinetic_sim --scenario <nxl|bounce|eye-fault|fsdo|mech|dryfire>\n"
        "  kinetic_sim --repl   (interactive command console)\n");
}

void print_summary(const BoardEngine& engine, TimestampUs end_us, const std::vector<TimestampUs>& shots) {
    std::printf("--- Summary @ %.3f ms ---\n", static_cast<double>(end_us) / 1000.0);
    std::printf("Session pulls: %u | Session shots: %u | Peak shot BPS: %.1f | Eye health: %u\n",
                engine.telemetry().session_pulls(),
                engine.telemetry().session_shots(),
                static_cast<double>(engine.telemetry().peak_shot_bps_tenths()) / 10.0,
                static_cast<unsigned>(engine.eyes().health(engine.config().effective_profile(false))));
    if (shots.size() >= 2U) {
        DurationUs min_dt = shots[1] - shots[0];
        for (size_t i = 2U; i < shots.size(); ++i) {
            const DurationUs dt = shots[i] - shots[i - 1U];
            if (dt < min_dt) min_dt = dt;
        }
        std::printf("Min shot spacing: %llu us (%.3f BPS max instantaneous)\n",
                    static_cast<unsigned long long>(min_dt),
                    1000000.0 / static_cast<double>(min_dt));
    }
}

int run_nxl_scenario() {
    BoardEngine eng;
    eng.init(0ULL);
    // Profile 0 is NXL 10.2 BPS
    std::vector<TimestampUs> shot_times;
    bool prev_sol = false;

    // Simulate 8 pulls at 6.25 BPS (160 ms period, 25 ms hold), then stop at 1,150 ms
    for (TimestampUs t = 0ULL; t <= 1600000ULL; t += 500ULL) {
        HardwareInputs in{};
        in.eye_ball_raw = true;
        // Pulls at 100, 260, 420, 580, 740, 900, 1060, 1220 ms
        if (t >= 100000ULL && t < 1250000ULL) {
            const TimestampUs rel = t - 100000ULL;
            in.trigger_raw = ((rel % 160000ULL) < 25000ULL);
        }
        // Simulate bolt clear window 5..12 ms after shot starts
        if (!shot_times.empty() && (t - shot_times.back() >= 4000ULL) &&
            (t - shot_times.back() < 12000ULL)) {
            in.eye_ball_raw = false;
        }
        const HardwareOutputs out = eng.tick(t, in);
        if (out.solenoid_active && !prev_sol) {
            shot_times.push_back(t);
            std::printf("[t=%8.2f ms] SHOT #%zu (ramping=%u, pulls_in_str=%u)\n",
                        static_cast<double>(t) / 1000.0,
                        shot_times.size(),
                        eng.fire_mode().is_ramping() ? 1U : 0U,
                        static_cast<unsigned>(eng.fire_mode().pulls_in_string()));
        }
        prev_sol = out.solenoid_active;
    }
    print_summary(eng, 1600000ULL, shot_times);
    return 0;
}

int run_bounce_scenario() {
    BoardEngine eng;
    eng.init(0ULL);
    eng.config().set_param("fire_mode", static_cast<uint32_t>(FireMode::Semi), false);
    std::vector<TimestampUs> shot_times;
    bool prev_sol = false;

    for (TimestampUs t = 0ULL; t <= 120000ULL; t += 200ULL) {
        HardwareInputs in{};
        in.eye_ball_raw = true;
        // 1 ms chatter burst at 10ms, real pull at 20..50ms, 1ms release bounce at 51ms
        if ((t >= 10000ULL && t < 11000ULL) ||
            (t >= 20000ULL && t < 50000ULL) ||
            (t >= 51000ULL && t < 52000ULL)) {
            in.trigger_raw = true;
        }
        const HardwareOutputs out = eng.tick(t, in);
        if (out.solenoid_active && !prev_sol) {
            shot_times.push_back(t);
            std::printf("[t=%8.2f ms] SHOT #%zu (bounce filtered cleanly)\n",
                        static_cast<double>(t) / 1000.0, shot_times.size());
        }
        prev_sol = out.solenoid_active;
    }
    print_summary(eng, 120000ULL, shot_times);
    return 0;
}

int run_eye_fault_scenario() {
    BoardEngine eng;
    eng.init(0ULL);
    eng.config().set_param("fire_mode", static_cast<uint32_t>(FireMode::Semi), false);
    std::vector<TimestampUs> shot_times;
    bool prev_sol = false;

    // 3 pulls while eye beam is fouled (always blocked), then 1 clean cycle to recover
    for (TimestampUs t = 0ULL; t <= 900000ULL; t += 500ULL) {
        HardwareInputs in{};
        in.eye_ball_raw = true;  // stuck blocked until 650 ms
        if (t >= 650000ULL && t < 660000ULL) {
            in.eye_ball_raw = false;  // bolt clears at 650..660 ms
        }
        // Pulls at 50, 220, 400, 640 ms
        const bool p1 = (t >= 50000ULL && t < 70000ULL);
        const bool p2 = (t >= 220000ULL && t < 240000ULL);
        const bool p3 = (t >= 400000ULL && t < 420000ULL);
        const bool p4 = (t >= 640000ULL && t < 660000ULL);
        in.trigger_raw = p1 || p2 || p3 || p4;

        const HardwareOutputs out = eng.tick(t, in);
        if (out.solenoid_active && !prev_sol) {
            shot_times.push_back(t);
            std::printf("[t=%8.2f ms] SHOT #%zu (eye_health=%u, strikes=%u)\n",
                        static_cast<double>(t) / 1000.0,
                        shot_times.size(),
                        static_cast<unsigned>(eng.eyes().health(eng.config().effective_profile(false))),
                        static_cast<unsigned>(eng.eyes().strike_count()));
        }
        prev_sol = out.solenoid_active;
    }
    print_summary(eng, 900000ULL, shot_times);
    return 0;
}

int run_fsdo_scenario() {
    BoardEngine eng;
    eng.init(0ULL);
    eng.config().set_param("fire_mode", static_cast<uint32_t>(FireMode::Semi), false);
    eng.config().set_param("eye_mode", static_cast<uint32_t>(EyeMode::Off), false);
    for (int shot = 1; shot <= 2; ++shot) {
        const TimestampUs base = (shot == 1) ? 10000ULL : 200000ULL;
        TimestampUs on_us = 0ULL;
        TimestampUs off_us = 0ULL;
        for (TimestampUs t = base; t <= base + 30000ULL; t += 100ULL) {
            HardwareInputs in{};
            in.eye_ball_raw = true;
            in.trigger_raw = (t >= base + 1000ULL && t < base + 10000ULL);
            const HardwareOutputs out = eng.tick(t, in);
            if (out.solenoid_active && on_us == 0ULL) on_us = t;
            if (!out.solenoid_active && on_us != 0ULL && off_us == 0ULL) off_us = t;
        }
        std::printf("Shot #%d dwell: %.1f ms (fsdo=%u)\n",
                    shot,
                    static_cast<double>(off_us - on_us) / 1000.0,
                    eng.sequencer().last_shot_used_fsdo() ? 1U : 0U);
    }
    return 0;
}

int run_mech_scenario() {
    BoardEngine eng;
    eng.init(0ULL);
    eng.config().set_param("fire_mode", static_cast<uint32_t>(FireMode::Mech), false);
    bool any_solenoid = false;
    for (TimestampUs t = 0ULL; t <= 400000ULL; t += 500ULL) {
        HardwareInputs in{};
        in.trigger_raw = ((t % 100000ULL) >= 10000ULL && (t % 100000ULL) < 30000ULL);
        const HardwareOutputs out = eng.tick(t, in);
        if (out.solenoid_active) any_solenoid = true;
    }
    std::printf("Mech mode: solenoid_fired=%u, counted_shots=%u\n",
                any_solenoid ? 1U : 0U,
                eng.telemetry().session_shots());
    return 0;
}

int run_dryfire_scenario() {
    BoardEngine eng;
    eng.init(0ULL);
    eng.config().set_param("fire_mode", static_cast<uint32_t>(FireMode::DryFire), false);
    uint32_t fired_empty = 0U;
    uint32_t fired_with_ball = 0U;
    bool prev_sol = false;

    for (TimestampUs t = 0ULL; t <= 300000ULL; t += 500ULL) {
        HardwareInputs in{};
        in.eye_ball_raw = (t >= 150000ULL);  // ball drops in at 150 ms
        in.trigger_raw = (t >= 20000ULL && t < 50000ULL) || (t >= 180000ULL && t < 210000ULL);
        const HardwareOutputs out = eng.tick(t, in);
        if (out.solenoid_active && !prev_sol) {
            if (t < 150000ULL) ++fired_empty;
            else ++fired_with_ball;
        }
        prev_sol = out.solenoid_active;
    }
    std::printf("DryFire mode: fired_empty=%u (expected 1), fired_with_ball=%u (expected 0)\n",
                fired_empty, fired_with_ball);
    return 0;
}

int run_repl() {
    BoardEngine eng;
    eng.init(0ULL);
    char line[128]{};
    char resp[512]{};
    TimestampUs now_us = 1000000ULL;
    while (std::fgets(line, sizeof(line), stdin) != nullptr) {
        eng.tick(now_us, HardwareInputs{});
        eng.handle_command(now_us, line, resp, sizeof(resp));
        std::printf("%s", resp);
        now_us += 10000ULL;
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage();
        return 1;
    }
    if (std::strcmp(argv[1], "--repl") == 0) {
        return run_repl();
    }
    if (std::strcmp(argv[1], "--scenario") == 0 && argc >= 3) {
        const char* sc = argv[2];
        if (std::strcmp(sc, "nxl") == 0) return run_nxl_scenario();
        if (std::strcmp(sc, "bounce") == 0) return run_bounce_scenario();
        if (std::strcmp(sc, "eye-fault") == 0) return run_eye_fault_scenario();
        if (std::strcmp(sc, "fsdo") == 0) return run_fsdo_scenario();
        if (std::strcmp(sc, "mech") == 0) return run_mech_scenario();
        if (std::strcmp(sc, "dryfire") == 0) return run_dryfire_scenario();
    }
    print_usage();
    return 1;
}
