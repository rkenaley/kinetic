#pragma once

#include <cstdint>

#include "kinetic/config.hpp"
#include "kinetic/types.hpp"

namespace kinetic::hal {

/// Abstract hardware interface implemented per target (ESP32-C6, RP2040, host simulator).
class IBoardHal {
public:
    virtual ~IBoardHal() = default;

    virtual TimestampUs micros() const = 0;
    virtual HardwareInputs read_inputs() = 0;
    virtual void apply_outputs(const HardwareOutputs& out) = 0;
    virtual void enter_deep_sleep() = 0;
};

/// Abstract non-volatile storage interface (NVS / EEPROM / file-backed in host sim).
class IStorageHal {
public:
    virtual ~IStorageHal() = default;

    virtual bool load_config(ConfigBlob& out_blob) = 0;
    virtual bool save_config(const ConfigBlob& blob) = 0;
};

}  // namespace kinetic::hal
