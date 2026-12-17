#pragma once

#include <stdint.h>
#include <Identity/DeviceName.h>

namespace prestatir {

constexpr uint8_t batteryPin = 3;
constexpr float batteryDivider = 2.0f; // Vbatterie / Vadc

constexpr uint8_t minBrightnessPercent = 10;
constexpr uint8_t maxBrightnessPercent = 100;

struct DeviceSettings {
    char name[maxDeviceNameBytes + 1]{};
    uint8_t redPercent = maxBrightnessPercent;
    uint8_t greenPercent = maxBrightnessPercent;
};

constexpr bool validBrightnessPercent(uint32_t percent) {
    return percent >= minBrightnessPercent && percent <= maxBrightnessPercent;
}

class LedDriver {
public:
    bool begin();
    void set(uint8_t red, uint8_t green);

    // Un niveau PWM non nul ne doit pas s'éteindre après arrondi.
    static uint8_t scaleLevel(uint8_t level, uint8_t percent) {
        if (level == 0) return 0;
        const uint32_t scaled = (static_cast<uint32_t>(level) * percent + 50) / 100;
        if (scaled > 255) return 255;
        return scaled == 0 ? 1 : static_cast<uint8_t>(scaled);
    }
};

} // namespace prestatir
