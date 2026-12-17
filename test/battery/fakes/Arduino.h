#pragma once

#include <stdint.h>

constexpr int INPUT = 1;
constexpr int ADC_11db = 3;
inline int digitalPinToAnalogChannel(uint8_t pin) { return pin == 4 ? 4 : -1; }
inline void pinMode(uint8_t, int) {}
inline void analogReadResolution(int) {}
inline void analogSetPinAttenuation(uint8_t, int) {}
uint32_t analogReadMilliVolts(uint8_t pin);

struct FakeSerial {
    unsigned messages = 0;
    void printf(const char*, ...) { ++messages; }
};
extern FakeSerial Serial;
