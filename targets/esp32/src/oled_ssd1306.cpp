#include "oled_ssd1306.hpp"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>
#include <cstring>

namespace kinetic::esp32 {

namespace {

// Compact 5x7 uppercase/symbol ASCII font covering ' ' (0x20) .. 'Z' (0x5A).
// Lowercase letters are folded to uppercase to keep flash overhead minimal (~300 B).
constexpr uint8_t kFont5x7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00},  // ' '
    {0x00, 0x00, 0x5F, 0x00, 0x00},  // '!'
    {0x00, 0x07, 0x00, 0x07, 0x00},  // '"'
    {0x14, 0x7F, 0x14, 0x7F, 0x14},  // '#'
    {0x24, 0x2A, 0x7F, 0x2A, 0x12},  // '$'
    {0x23, 0x13, 0x08, 0x64, 0x62},  // '%'
    {0x36, 0x49, 0x55, 0x22, 0x50},  // '&'
    {0x00, 0x05, 0x03, 0x00, 0x00},  // '''
    {0x00, 0x1C, 0x22, 0x41, 0x00},  // '('
    {0x00, 0x41, 0x22, 0x1C, 0x00},  // ')'
    {0x14, 0x08, 0x3E, 0x08, 0x14},  // '*'
    {0x08, 0x08, 0x3E, 0x08, 0x08},  // '+'
    {0x00, 0x50, 0x30, 0x00, 0x00},  // ','
    {0x08, 0x08, 0x08, 0x08, 0x08},  // '-'
    {0x00, 0x60, 0x60, 0x00, 0x00},  // '.'
    {0x20, 0x10, 0x08, 0x04, 0x02},  // '/'
    {0x3E, 0x51, 0x49, 0x45, 0x3E},  // '0'
    {0x00, 0x42, 0x7F, 0x40, 0x00},  // '1'
    {0x42, 0x61, 0x51, 0x49, 0x46},  // '2'
    {0x21, 0x41, 0x45, 0x4B, 0x31},  // '3'
    {0x18, 0x14, 0x12, 0x7F, 0x10},  // '4'
    {0x27, 0x45, 0x45, 0x45, 0x39},  // '5'
    {0x3C, 0x4A, 0x49, 0x49, 0x30},  // '6'
    {0x01, 0x71, 0x09, 0x05, 0x03},  // '7'
    {0x36, 0x49, 0x49, 0x49, 0x36},  // '8'
    {0x06, 0x49, 0x49, 0x29, 0x1E},  // '9'
    {0x00, 0x36, 0x36, 0x00, 0x00},  // ':'
    {0x00, 0x56, 0x36, 0x00, 0x00},  // ';'
    {0x08, 0x14, 0x22, 0x41, 0x00},  // '<'
    {0x14, 0x14, 0x14, 0x14, 0x14},  // '='
    {0x00, 0x41, 0x22, 0x14, 0x08},  // '>'
    {0x02, 0x01, 0x51, 0x09, 0x06},  // '?'
    {0x32, 0x49, 0x79, 0x41, 0x3E},  // '@'
    {0x7E, 0x11, 0x11, 0x11, 0x7E},  // 'A'
    {0x7F, 0x49, 0x49, 0x49, 0x36},  // 'B'
    {0x3E, 0x41, 0x41, 0x41, 0x22},  // 'C'
    {0x7F, 0x41, 0x41, 0x22, 0x1C},  // 'D'
    {0x7F, 0x49, 0x49, 0x49, 0x41},  // 'E'
    {0x7F, 0x09, 0x09, 0x09, 0x01},  // 'F'
    {0x3E, 0x41, 0x49, 0x49, 0x7A},  // 'G'
    {0x7F, 0x08, 0x08, 0x08, 0x7F},  // 'H'
    {0x00, 0x41, 0x7F, 0x41, 0x00},  // 'I'
    {0x20, 0x40, 0x41, 0x3F, 0x01},  // 'J'
    {0x7F, 0x08, 0x14, 0x22, 0x41},  // 'K'
    {0x7F, 0x40, 0x40, 0x40, 0x40},  // 'L'
    {0x7F, 0x02, 0x0C, 0x02, 0x7F},  // 'M'
    {0x7F, 0x04, 0x08, 0x10, 0x7F},  // 'N'
    {0x3E, 0x41, 0x41, 0x41, 0x3E},  // 'O'
    {0x7F, 0x09, 0x09, 0x09, 0x06},  // 'P'
    {0x3E, 0x41, 0x51, 0x21, 0x5E},  // 'Q'
    {0x7F, 0x09, 0x19, 0x29, 0x46},  // 'R'
    {0x46, 0x49, 0x49, 0x49, 0x31},  // 'S'
    {0x01, 0x01, 0x7F, 0x01, 0x01},  // 'T'
    {0x3F, 0x40, 0x40, 0x40, 0x3F},  // 'U'
    {0x1F, 0x20, 0x40, 0x20, 0x1F},  // 'V'
    {0x3F, 0x40, 0x38, 0x40, 0x3F},  // 'W'
    {0x63, 0x14, 0x08, 0x14, 0x63},  // 'X'
    {0x07, 0x08, 0x70, 0x08, 0x07},  // 'Y'
    {0x61, 0x51, 0x49, 0x45, 0x43},  // 'Z'
    {0x00, 0x7F, 0x41, 0x41, 0x00},  // '['
    {0x02, 0x04, 0x08, 0x10, 0x20},  // '\'
    {0x00, 0x41, 0x41, 0x7F, 0x00},  // ']'
};

const char* mode_label(uint8_t mode) {
    switch (mode) {
        case 0: return "SEMI";
        case 1: return "NXL ";
        case 2: return "RAMP";
        case 3: return "BRST";
        case 4: return "AUTO";
        case 5: return "RESP";
        case 6: return "MECH";
        case 7: return "DRY ";
        default: return "????";
    }
}

const char* eye_label(uint8_t health, bool ball_ready) {
    switch (health) {
        case 0: return "OFF ";
        case 1: return ball_ready ? "BALL" : "CLR ";
        case 2: return "WARN";
        case 3: return "FLT ";
        default: return "????";
    }
}

const char* fault_label(uint8_t fault) {
    switch (fault) {
        case 1: return "EYE-TO";
        case 2: return "EYE-BK";
        case 3: return "LOWBAT";
        case 4: return "DWLCLM";
        case 5: return "CFGBAD";
        case 6: return "LOCKED";
        default: return "";
    }
}

}  // namespace

bool OledSsd1306::probe_addr(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

void OledSsd1306::send_cmd(uint8_t cmd) {
    Wire.beginTransmission(addr_);
    Wire.write(0x00);
    Wire.write(cmd);
    Wire.endTransmission();
}

void OledSsd1306::send_cmds(const uint8_t* cmds, size_t len) {
    Wire.beginTransmission(addr_);
    Wire.write(0x00);
    for (size_t i = 0; i < len; ++i) {
        Wire.write(cmds[i]);
    }
    Wire.endTransmission();
}

bool OledSsd1306::init(int sda_pin, int scl_pin) {
    Wire.begin(sda_pin, scl_pin, 400000U);
    if (probe_addr(0x3CU)) {
        addr_ = 0x3CU;
    } else if (probe_addr(0x3DU)) {
        addr_ = 0x3DU;
    } else {
        present_ = false;
        return false;
    }

    // Standard 128x32 SSD1306 initialization sequence (internal charge pump).
    static constexpr uint8_t kInitSeq[] = {
        0xAE,        // Display off
        0xD5, 0x80,  // Clock divide
        0xA8, 0x1F,  // Multiplex ratio: 32 rows (0x1F = 31)
        0xD3, 0x00,  // Display offset: 0
        0x40,        // Start line: 0
        0x8D, 0x14,  // Enable charge pump
        0x20, 0x00,  // Horizontal addressing mode
        0xA1,        // Segment remap
        0xC8,        // COM scan direction
        0xDA, 0x02,  // COM pins config for 128x32
        0x81, 0x8F,  // Contrast
        0xD9, 0xF1,  // Pre-charge period
        0xDB, 0x40,  // VCOMH deselect level
        0xA4,        // Display follows RAM
        0xA6,        // Normal (non-inverted)
        0xAF,        // Display on
    };
    send_cmds(kInitSeq, sizeof(kInitSeq));
    present_ = true;
    clear();
    draw_line(0, "KINETIC v1.0");
    draw_line(1, "READY - BLE: ON");
    flush();
    return true;
}

void OledSsd1306::clear() {
    std::memset(fb_, 0, sizeof(fb_));
}

void OledSsd1306::draw_glyph(uint8_t row, uint8_t col_px, char c) {
    if (row >= 4U || col_px > 123U) {
        return;
    }
    if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - ('a' - 'A'));
    }
    if (c < 0x20 || c > ']') {
        c = ' ';
    }
    const uint8_t* glyph = kFont5x7[static_cast<size_t>(c - 0x20)];
    const size_t base = static_cast<size_t>(row) * 128U + col_px;
    for (size_t i = 0; i < 5U; ++i) {
        fb_[base + i] = glyph[i];
    }
}

void OledSsd1306::draw_line(uint8_t row, const char* text) {
    if (row >= 4U) {
        return;
    }
    std::memset(&fb_[static_cast<size_t>(row) * 128U], 0, 128U);
    if (text == nullptr) {
        return;
    }
    uint8_t x = 0U;
    for (size_t i = 0; text[i] != '\0' && x <= 122U; ++i) {
        draw_glyph(row, x, text[i]);
        x = static_cast<uint8_t>(x + 6U);
    }
}

void OledSsd1306::flush() {
    if (!present_) {
        return;
    }
    static constexpr uint8_t kSetWindow[] = {
        0x21, 0x00, 0x7F,  // Column 0..127
        0x22, 0x00, 0x03,  // Page 0..3
    };
    send_cmds(kSetWindow, sizeof(kSetWindow));

    // Chunk into 16-byte I2C data packets to stay well inside Wire TX buffer.
    constexpr size_t kChunk = 16U;
    for (size_t off = 0U; off < sizeof(fb_); off += kChunk) {
        Wire.beginTransmission(addr_);
        Wire.write(0x40);
        Wire.write(&fb_[off], kChunk);
        Wire.endTransmission();
    }
}

void OledSsd1306::render_status(const OledStatusView& v) {
    if (!present_) {
        return;
    }
    char line[24]{};

    std::snprintf(line,
                  sizeof(line),
                  "KINETIC P%u %s%s",
                  static_cast<unsigned>(v.profile_index + 1U),
                  v.ble_connected ? "BLE " : "    ",
                  v.tourney_lock ? "[LCK]" : "[UNL]");
    draw_line(0, line);

    std::snprintf(line,
                  sizeof(line),
                  "MODE:%s %s",
                  mode_label(v.fire_mode),
                  v.ramping ? "RAMP!" : "     ");
    draw_line(1, line);

    const unsigned bps_whole = v.live_bps_tenths / 10U;
    const unsigned bps_frac = v.live_bps_tenths % 10U;
    std::snprintf(line,
                  sizeof(line),
                  "SH:%-5lu %2u.%u BPS",
                  static_cast<unsigned long>(v.session_shots),
                  bps_whole,
                  bps_frac);
    draw_line(2, line);

    const unsigned batt_v = v.battery_mv / 1000U;
    const unsigned batt_d = (v.battery_mv % 1000U) / 100U;
    if (v.last_fault != 0U) {
        std::snprintf(line,
                      sizeof(line),
                      "FLT:%-6s %u.%uV",
                      fault_label(v.last_fault),
                      batt_v,
                      batt_d);
    } else {
        std::snprintf(line,
                      sizeof(line),
                      "EYE:%-4s   %u.%uV",
                      eye_label(v.eye_health, v.ball_ready),
                      batt_v,
                      batt_d);
    }
    draw_line(3, line);

    flush();
}

void OledSsd1306::set_power(bool on) {
    if (!present_) {
        return;
    }
    send_cmd(on ? 0xAF : 0xAE);
}

}  // namespace kinetic::esp32
