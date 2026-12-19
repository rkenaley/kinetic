#include <cstddef>
#include <cstdint>
#include <cstring>

#include "kinetic/kinetic_c.h"

namespace {

// Zero-heap static storage for the active BoardEngine instance inside WASM linear memory.
alignas(16) uint8_t g_engine_mem[4096];
kinetic_engine_t* g_eng = nullptr;

kinetic_inputs_t g_in{};
kinetic_outputs_t g_out{};
kinetic_telem_snapshot_t g_telem{};
char g_cmd[256]{};
char g_resp[1024]{};

}  // namespace

extern "C" {

__attribute__((export_name("wasm_struct_layout_hash")))
uint32_t wasm_struct_layout_hash(void) {
    return (static_cast<uint32_t>(sizeof(kinetic_inputs_t)) << 16U) |
           (static_cast<uint32_t>(sizeof(kinetic_outputs_t)) << 8U) |
           static_cast<uint32_t>(sizeof(kinetic_telem_snapshot_t));
}

__attribute__((export_name("wasm_init")))
uint32_t wasm_init(uint64_t now_us) {
    const size_t need = kinetic_engine_sizeof();
    if (need > sizeof(g_engine_mem)) {
        return 0U;
    }
    if (g_eng != nullptr) {
        kinetic_engine_deinit_in_place(g_eng);
        g_eng = nullptr;
    }
    g_eng = kinetic_engine_init_in_place(g_engine_mem, sizeof(g_engine_mem), now_us);
    if (g_eng == nullptr) {
        return 0U;
    }
    std::memset(&g_in, 0, sizeof(g_in));
    g_in.battery_mv = 4000U;
    std::memset(&g_out, 0, sizeof(g_out));
    kinetic_engine_get_telem(g_eng, now_us, &g_telem);
    return 1U;
}

__attribute__((export_name("wasm_reset")))
void wasm_reset(uint64_t now_us) {
    if (g_eng != nullptr) {
        kinetic_engine_reset(g_eng, now_us);
        kinetic_engine_get_telem(g_eng, now_us, &g_telem);
    }
}

__attribute__((export_name("wasm_in_ptr")))
kinetic_inputs_t* wasm_in_ptr(void) {
    return &g_in;
}

__attribute__((export_name("wasm_out_ptr")))
const kinetic_outputs_t* wasm_out_ptr(void) {
    return &g_out;
}

__attribute__((export_name("wasm_telem_ptr")))
const kinetic_telem_snapshot_t* wasm_telem_ptr(void) {
    return &g_telem;
}

__attribute__((export_name("wasm_cmd_ptr")))
char* wasm_cmd_ptr(void) {
    return g_cmd;
}

__attribute__((export_name("wasm_resp_ptr")))
const char* wasm_resp_ptr(void) {
    return g_resp;
}

__attribute__((export_name("wasm_tick")))
void wasm_tick(uint64_t now_us) {
    if (g_eng == nullptr) {
        return;
    }
    kinetic_engine_tick(g_eng, now_us, &g_in, &g_out);
    kinetic_engine_get_telem(g_eng, now_us, &g_telem);
}

__attribute__((export_name("wasm_handle_cmd")))
uint32_t wasm_handle_cmd(uint64_t now_us) {
    if (g_eng == nullptr) {
        return 0U;
    }
    const size_t n =
        kinetic_engine_handle_cmd(g_eng, now_us, g_cmd, g_resp, sizeof(g_resp));
    kinetic_engine_get_telem(g_eng, now_us, &g_telem);
    return static_cast<uint32_t>(n);
}

}  // extern "C"
