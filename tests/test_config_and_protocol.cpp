#include <cstring>

#include "kinetic/config.hpp"
#include "kinetic/eye_controller.hpp"
#include "kinetic/protocol.hpp"
#include "kinetic/telemetry.hpp"
#include "test_framework.hpp"

using namespace kinetic;

KINETIC_TEST(config_crc_roundtrip_and_corruption_recovery) {
    ConfigStore store;
    CHECK_EQ(static_cast<uint8_t>(store.set_param("dwell_tenths_ms", 145U, false)),
             static_cast<uint8_t>(ParamResult::Ok));

    ConfigBlob blob{};
    store.export_blob(blob);

    ConfigStore loaded;
    CHECK(loaded.import_blob(blob));
    uint32_t dwell = 0U;
    CHECK(loaded.get_param("dwell_tenths_ms", dwell));
    CHECK_EQ(dwell, 145U);

    // Corrupt 1 byte -> import_blob must fail and restore factory defaults (100 = 10.0 ms)
    blob.profiles[0].dwell_tenths_ms ^= 0x00FFU;
    CHECK(!loaded.import_blob(blob));
    CHECK(loaded.get_param("dwell_tenths_ms", dwell));
    CHECK_EQ(dwell, 100U);
}

KINETIC_TEST(config_tournament_lock_clamps_runtime_and_blocks_writes) {
    ConfigStore store;
    // Configure illegal-for-NXL settings while unlocked
    store.set_param("fire_mode", static_cast<uint32_t>(FireMode::Auto), false);
    store.set_param("rof_cap_eyes_on_tenths", 180U, false);  // 18.0 BPS
    store.set_param("pull_time_tenths_ms", 5U, false);       // 0.5 ms

    // Unlocked returns raw values
    MarkerProfile unlocked = store.effective_profile(false);
    CHECK_EQ(static_cast<uint8_t>(unlocked.fire_mode), static_cast<uint8_t>(FireMode::Auto));
    CHECK_EQ(unlocked.rof_cap_eyes_on_tenths, 180U);

    // Locked clamps immediately to NXL <= 10.5 BPS and >= 1.0 ms trigger filters
    MarkerProfile locked = store.effective_profile(true);
    CHECK_EQ(static_cast<uint8_t>(locked.fire_mode), static_cast<uint8_t>(FireMode::Nxl));
    CHECK_EQ(locked.rof_cap_eyes_on_tenths, 105U);
    CHECK_EQ(locked.ramp_kick_in_shots, 3U);
    CHECK_EQ(locked.ramp_kick_in_bps_tenths, 50U);
    CHECK_EQ(locked.ramp_sustain_bps_tenths, 50U);
    CHECK_EQ(locked.ramp_restart_ms, 0U);
    CHECK(locked.pull_time_tenths_ms >= 10U);

    // Locked writes to ROF/fire_mode are rejected; dwell remains tunable
    CHECK_EQ(static_cast<uint8_t>(store.set_param("rof_cap_eyes_on_tenths", 150U, true)),
             static_cast<uint8_t>(ParamResult::TourneyLocked));
    CHECK_EQ(static_cast<uint8_t>(store.set_param("dwell_tenths_ms", 110U, true)),
             static_cast<uint8_t>(ParamResult::Ok));
}

KINETIC_TEST(protocol_parses_commands_and_enforces_lock) {
    ConfigStore cfg;
    Telemetry telem;
    telem.reset(0ULL, 600U);
    EyeController eyes;
    eyes.reset(cfg.raw_profile());

    ProtocolContext ctx{cfg, telem, eyes, false, false, false, 100000ULL, false};
    char out[512]{};

    process_command_line("GET INFO\n", ctx, out, sizeof(out));
    CHECK(std::strstr(out, "\"fw\":\"kinetic-1.0.0\"") != nullptr);

    process_command_line("GET CONFIG\n", ctx, out, sizeof(out));
    CHECK(std::strstr(out, "\"hold_duty\":50") != nullptr);
    CHECK(std::strstr(out, "\"peak_tm\":20") != nullptr);

    process_command_line("GET TELEM\n", ctx, out, sizeof(out));
    CHECK(std::strstr(out, "\"mode\":1") != nullptr);
    CHECK(std::strstr(out, "\"profile\":0") != nullptr);

    process_command_line("SET dwell_tenths_ms 115\r\n", ctx, out, sizeof(out));
    CHECK(std::strcmp(out, "OK\n") == 0);
    CHECK(ctx.config_dirty);

    process_command_line("SET unknown_key 1\n", ctx, out, sizeof(out));
    CHECK(std::strcmp(out, "ERR UNKNOWN_KEY\n") == 0);

    ctx.tourney_lock = true;
    process_command_line("SET rof_cap_eyes_on_tenths 150\n", ctx, out, sizeof(out));
    CHECK(std::strcmp(out, "ERR TOURNEY_LOCKED\n") == 0);
    CHECK_EQ(static_cast<uint8_t>(telem.last_fault()),
             static_cast<uint8_t>(FaultCode::TourneyLockedWrite));
}
