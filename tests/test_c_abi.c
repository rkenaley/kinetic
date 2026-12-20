#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kinetic/kinetic_c.h"

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__, #cond); \
            return 1;                                                        \
        }                                                                    \
    } while (0)

int main(void) {
    CHECK(sizeof(kinetic_inputs_t) == 12U);
    CHECK(sizeof(kinetic_outputs_t) == 24U);
    CHECK(sizeof(kinetic_telem_snapshot_t) == 36U);
    CHECK(strcmp(kinetic_version(), "kinetic-1.0.0") == 0);

    /* 1. Zero-heap in-place allocation test */
    uint8_t stack_buf[4096];
    const size_t need = kinetic_engine_sizeof();
    const size_t align = kinetic_engine_alignof();
    CHECK(need > 0U && need <= sizeof(stack_buf) - 64U);
    uintptr_t raw = (uintptr_t)stack_buf;
    uintptr_t aligned = (raw + (align - 1U)) & ~(uintptr_t)(align - 1U);

    kinetic_engine_t* eng = kinetic_engine_init_in_place((void*)aligned, need, 0ULL);
    CHECK(eng != NULL);

    char resp[512];
    size_t n = kinetic_engine_handle_cmd(eng, 0ULL, "GET INFO", resp, sizeof(resp));
    CHECK(n > 0U && strstr(resp, "\"fw\":\"kinetic-1.0.0\"") != NULL);

    /* 2. 4-pull NXL string via pure C99 loop */
    uint64_t shot_times[16];
    size_t shot_count = 0U;
    uint8_t prev_sol = 0U;
    const uint64_t pulls[4] = {100000ULL, 260000ULL, 420000ULL, 580000ULL};

    for (uint64_t t = 0ULL; t <= 900000ULL; t += 500ULL) {
        kinetic_inputs_t in;
        memset(&in, 0, sizeof(in));
        in.eye_ball_raw = 1U;
        in.tourney_lock = 1U;
        in.battery_mv = 4000U;
        for (size_t p = 0U; p < 4U; ++p) {
            if (t >= pulls[p] && t < pulls[p] + 20000ULL) {
                in.trigger_raw = 1U;
            }
        }
        if (shot_count > 0U && (t - shot_times[shot_count - 1U] >= 3000ULL) &&
            (t - shot_times[shot_count - 1U] < 10000ULL)) {
            in.eye_ball_raw = 0U;
        }
        kinetic_outputs_t out;
        kinetic_engine_tick(eng, t, &in, &out);
        if (out.solenoid_active && !prev_sol) {
            CHECK(shot_count < 16U);
            shot_times[shot_count++] = t;
        }
        prev_sol = out.solenoid_active;
    }

    CHECK(shot_count >= 5U);
    for (size_t i = 1U; i < shot_count; ++i) {
        CHECK(shot_times[i] - shot_times[i - 1U] >= 95239ULL);
    }
    CHECK(shot_times[shot_count - 1U] <= 780000ULL);

    kinetic_telem_snapshot_t telem;
    kinetic_engine_get_telem(eng, 900000ULL, &telem);
    CHECK(telem.session_shots == (uint32_t)shot_count);
    CHECK(telem.ramping_active == 0U);

    /* Tournament lock blocks ROF writes */
    kinetic_engine_handle_cmd(eng, 900000ULL, "SET rof_cap_eyes_on_tenths 180", resp, sizeof(resp));
    CHECK(strcmp(resp, "ERR TOURNEY_LOCKED\n") == 0);

    kinetic_engine_deinit_in_place(eng);

    /* 3. Heap create + config export/import roundtrip */
    kinetic_engine_t* heap_eng = kinetic_engine_create(0ULL);
    CHECK(heap_eng != NULL);
    kinetic_engine_handle_cmd(heap_eng, 0ULL, "SET dwell_tenths_ms 135", resp, sizeof(resp));
    CHECK(strcmp(resp, "OK\n") == 0);

    const size_t blob_sz = kinetic_config_blob_size();
    uint8_t* blob = (uint8_t*)malloc(blob_sz);
    CHECK(blob != NULL);
    CHECK(kinetic_engine_export_config(heap_eng, blob, blob_sz) == 1);

    kinetic_engine_reset(heap_eng, 0ULL);
    CHECK(kinetic_engine_import_config(heap_eng, blob, blob_sz, 0ULL) == 1);
    kinetic_engine_handle_cmd(heap_eng, 0ULL, "GET CONFIG", resp, sizeof(resp));
    CHECK(strstr(resp, "\"dwell\":135") != NULL);

    free(blob);
    kinetic_engine_destroy(heap_eng);

    printf("C99 ABI test passed (%zu shots, zero errors).\n", shot_count);
    return 0;
}
