#pragma once

#include <cstddef>

namespace kinetic::esp32 {

/// Minimal Nordic UART Service (NUS) BLE GATT server for zero-app-store Web Bluetooth.
class BleUartServer {
public:
    void init();
    bool is_connected() const { return connected_; }

    /// Pops one completed newline-terminated command (without trailing CR/LF).
    /// Returns true if a command was written into `out_cmd`.
    bool pop_command(char* out_cmd, size_t out_cap);

    /// Sends a response string via BLE Notify chunks (respecting MTU chunks).
    void send_response(const char* resp, size_t len);

private:
    bool connected_ = false;
    friend class ServerCallbacks;
    friend class RxCallbacks;
};

}  // namespace kinetic::esp32
