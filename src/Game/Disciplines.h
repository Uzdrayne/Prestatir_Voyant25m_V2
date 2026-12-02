#pragma once

#include "SeriesEngine.h"

#include <stddef.h>

namespace prestatir {

struct Discipline {
    const char* name;
    uint32_t redMs;
    uint32_t greenMs;
    uint8_t repetitions;
};

constexpr size_t presetDisciplineCount = 8;
const Discipline* presetDiscipline(size_t index);

} // namespace prestatir
