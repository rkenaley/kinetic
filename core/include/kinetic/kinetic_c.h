#ifndef KINETIC_C_H
#define KINETIC_C_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(KINETIC_BUILD_SHARED)
#define KINETIC_API __declspec(dllexport)
#elif defined(KINETIC_USE_SHARED)
#define KINETIC_API __declspec(dllimport)
#else
#define KINETIC_API
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define KINETIC_API __attribute__((visibility("default")))
#else
#define KINETIC_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define KINETIC_ABI_VERSION 1U

typedef struct kinetic_engine kinetic_engine_t;

/* 12 bytes, naturally aligned */
typedef struct kinetic_inputs {
    uint8_t trigger_raw;
    uint8_t eye_ball_raw;
    uint8_t tourney_lock;
    uint8_t power_button;
    uint16_t trigger_adc;
    uint16_t eye_adc_on;
    uint16_t eye_adc_off;
    uint16_t battery_mv;
} kinetic_inputs_t;

/* 24 bytes, naturally aligned */
typedef struct kinetic_outputs {
    uint64_t solenoid_remaining_us;
    uint16_t buzzer_hz;
    uint8_t solenoid_active;
    uint8_t solenoid_pwm_pct;
    uint8_t eye_tx_enable;
    uint8_t led_r;
    uint8_t led_g;
    uint8_t led_b;
    uint8_t led_pattern;
    uint8_t sleep_requested;
    uint8_t reserved[6];
} kinetic_outputs_t;

/* 36 bytes, naturally aligned */
typedef struct kinetic_telem_snapshot {
    uint32_t session_shots;
    uint32_t lifetime_shots;
    uint32_t session_pulls;
    int32_t eye_signal_delta;
    uint16_t live_shot_bps_tenths;
    uint16_t peak_shot_bps_tenths;
    uint16_t live_pull_bps_tenths;
    uint16_t peak_pull_bps_tenths;
    uint16_t battery_mv;
    uint16_t game_timer_remaining_sec;
    uint8_t active_profile;
    uint8_t fire_mode;
    uint8_t eye_health;
    uint8_t last_fault;
    uint8_t trigger_pulled;
    uint8_t ramping_active;
    uint8_t ball_ready;
    uint8_t brownout;
} kinetic_telem_snapshot_t;

KINETIC_API const char* kinetic_version(void);

KINETIC_API size_t kinetic_engine_sizeof(void);
KINETIC_API size_t kinetic_engine_alignof(void);

KINETIC_API kinetic_engine_t* kinetic_engine_init_in_place(void* mem,
                                                           size_t mem_size,
                                                           uint64_t now_us);
KINETIC_API void kinetic_engine_deinit_in_place(kinetic_engine_t* eng);

#ifndef KINETIC_NO_HEAP
KINETIC_API kinetic_engine_t* kinetic_engine_create(uint64_t now_us);
KINETIC_API void kinetic_engine_destroy(kinetic_engine_t* eng);
#endif

KINETIC_API void kinetic_engine_reset(kinetic_engine_t* eng, uint64_t now_us);

KINETIC_API void kinetic_engine_tick(kinetic_engine_t* eng,
                                     uint64_t now_us,
                                     const kinetic_inputs_t* in,
                                     kinetic_outputs_t* out);

KINETIC_API size_t kinetic_engine_handle_cmd(kinetic_engine_t* eng,
                                           uint64_t now_us,
                                           const char* cmd,
                                           char* out_buf,
                                           size_t out_cap);

KINETIC_API void kinetic_engine_get_telem(const kinetic_engine_t* eng,
                                          uint64_t now_us,
                                          kinetic_telem_snapshot_t* out_telem);

KINETIC_API size_t kinetic_config_blob_size(void);

KINETIC_API int kinetic_engine_export_config(const kinetic_engine_t* eng,
                                             void* out_blob,
                                             size_t blob_cap);

KINETIC_API int kinetic_engine_import_config(kinetic_engine_t* eng,
                                             const void* blob,
                                             size_t blob_size,
                                             uint64_t now_us);

#ifdef __cplusplus
}
#endif

#endif /* KINETIC_C_H */
