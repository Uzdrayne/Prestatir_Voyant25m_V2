#include "HardwareSettings.h"

#include <Arduino.h>

namespace prestatir {
namespace {
constexpr uint8_t redPin = 5;
constexpr uint8_t greenPin = 6;
constexpr uint8_t redChannel = 0;
constexpr uint8_t greenChannel = 1;
constexpr uint32_t pwmFrequency = 5000;
constexpr uint8_t pwmResolution = 8;
}

bool LedDriver::begin() {
    if (ledcSetup(redChannel, pwmFrequency, pwmResolution) == 0
        || ledcSetup(greenChannel, pwmFrequency, pwmResolution) == 0) {
        return false;
    }
    ledcAttachPin(redPin, redChannel);
    ledcAttachPin(greenPin, greenChannel);
    set(0, 0);
    return true;
}

void LedDriver::set(uint8_t red, uint8_t green) {
    ledcWrite(greenChannel, 0);
    ledcWrite(redChannel, red);
    ledcWrite(greenChannel, green);
}

} // namespace prestatir
