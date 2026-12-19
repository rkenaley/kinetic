#include "ble_uart.hpp"

#include <Arduino.h>
#include <BLE.h>

#include <cstring>

#include "board_pins.hpp"

namespace kinetic::esp32 {

namespace {

BLEStream g_ble_serial(256);
char g_rx_buf[128]{};
size_t g_rx_len = 0U;

}  // namespace

void BleUartServer::init() {
    g_ble_serial.onConnect([this](const BLEConnInfo& /*conn_info*/) {
        connected_ = true;
    });
    g_ble_serial.onDisconnect([this](const BLEConnInfo& /*conn_info*/, uint8_t /*reason*/) {
        connected_ = g_ble_serial.isConnected();
    });
    g_ble_serial.begin(kBleDeviceName);
}

bool BleUartServer::pop_command(char* out_cmd, size_t out_cap) {
    if (out_cmd == nullptr || out_cap == 0U) {
        return false;
    }
    while (g_ble_serial.available() > 0) {
        const int raw = g_ble_serial.read();
        if (raw < 0) {
            break;
        }
        const char c = static_cast<char>(raw);
        if (c == '\n' || c == '\r') {
            if (g_rx_len > 0U) {
                const size_t n = (g_rx_len < out_cap - 1U) ? g_rx_len : (out_cap - 1U);
                std::memcpy(out_cmd, g_rx_buf, n);
                out_cmd[n] = '\0';
                g_rx_len = 0U;
                return true;
            }
        } else if (g_rx_len + 1U < sizeof(g_rx_buf)) {
            g_rx_buf[g_rx_len++] = c;
        }
    }
    return false;
}

void BleUartServer::send_response(const char* resp, size_t len) {
    if (!g_ble_serial.isConnected() || resp == nullptr || len == 0U) {
        return;
    }
    g_ble_serial.write(reinterpret_cast<const uint8_t*>(resp), len);
}

}  // namespace kinetic::esp32
