#include "Disciplines.h"

namespace prestatir {
namespace {
const Discipline presets[] = {
    {"Standard 10s", 7000, 10000, 1},
    {"Standard 20s", 7000, 20000, 1},
    {"Standard 150s", 7000, 150000, 1},
    {"Precision 300s", 7000, 300000, 1},
    {"Duel 3/7", 7000, 3000, 5},
    {"VO 4s", 7000, 4000, 1},
    {"VO 6s", 7000, 6000, 1},
    {"VO 8s", 7000, 8000, 1}
};
}

const Discipline* presetDiscipline(size_t index) {
    return index < presetDisciplineCount ? &presets[index] : nullptr;
}

} // namespace prestatir
