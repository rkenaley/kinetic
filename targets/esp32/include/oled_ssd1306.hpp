#pragma once

#include <cstddef>
#include <cstdint>

namespace kinetic::esp32 {

struct OledStatusView {
    uint8_t profile_index = 0U;
    uint8_t fire_mode = 0U;
    uint8_t eye_health = 0U;
    uint8_t last_fault = 0U;
    uint32_t session_shots = 0U;
    uint16_t live_bps_tenths = 0U;
    uint16_t battery_mv = 0U;
    bool tourney_lock = false;
    bool ramping = false;
    bool ball_ready = false;
    bool ble_connected = false;
};

/// Minimal zero-dependency I2C driver for commodity 0.91" 128x32 SSD1306 OLEDs.
/// Silently disables itself if no panel responds on 0x3C/0x3D at boot.
class OledSsd1306 {
public:
    bool init(int sda_pin, int scl_pin);
    bool is_present() const { return present_; }

    void clear();
    void draw_line(uint8_t row, const char* text);
    void flush();
    void render_status(const OledStatusView& view);
    void set_power(bool on);

private:
    bool probe_addr(uint8_t addr);
    void send_cmd(uint8_t cmd);
    void send_cmds(const uint8_t* cmds, size_t len);
    void draw_glyph(uint8_t row, uint8_t col_px, char c);

    bool present_ = false;
    uint8_t addr_ = 0x3CU;
    uint8_t fb_[128U * 4U]{};  // 128 cols x 4 pages (32 px tall)
};

}  // namespace kinetic::esp32
