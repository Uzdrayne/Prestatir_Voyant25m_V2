#pragma once

#include <stdint.h>

namespace prestatir {

class LedOutput {
public:
    bool begin();
    void set(uint8_t red, uint8_t green);
};

} // namespace prestatir
