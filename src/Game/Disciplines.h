#pragma once

#include "SeriesEngine.h"

#include <stddef.h>

namespace prestatir {

enum class DisciplineId : uint8_t {
    Standard10 = 1,
    Standard20,
    Standard150,
    Precision300,
    Duel37,
    Vo4,
    Vo6,
    Vo8
};

struct Discipline {
    DisciplineId id;
    const char* name;
    uint32_t redMs;
    uint32_t greenMs;
    uint8_t repetitions;
};

constexpr size_t presetDisciplineCount = 8;
const Discipline* presetDiscipline(size_t index);

} // namespace prestatir
