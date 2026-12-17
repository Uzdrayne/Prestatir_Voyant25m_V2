#pragma once

#include <stdint.h>

namespace prestatir {

struct SeriesConfig {
    uint32_t reloadMs;
    uint32_t redMs;
    uint32_t greenMs;
    uint8_t repetitions;

    bool operator==(const SeriesConfig& other) const {
        return reloadMs == other.reloadMs && redMs == other.redMs
            && greenMs == other.greenMs && repetitions == other.repetitions;
    }
};

constexpr uint32_t defaultReloadMs = 60000;

enum class SeriesState : uint8_t {
    Idle,
    Scheduled,
    Reloading,
    Red,
    Green,
    Finished
};

class SeriesEngine {
public:
    static bool validConfig(const SeriesConfig& config);
    bool configure(const SeriesConfig& config);
    bool schedule(uint32_t nowMs, uint32_t startMs);
    bool skipReload(uint32_t nowMs);
    bool stop();
    bool reset();
    void update(uint32_t nowMs);
    uint32_t remainingMs(uint32_t nowMs) const;

    SeriesState state() const { return state_; }
    uint8_t repetition() const { return repetition_; }
    const SeriesConfig& config() const { return config_; }

private:
    SeriesConfig config_{defaultReloadMs, 7000, 10000, 1};
    SeriesState state_ = SeriesState::Idle;
    uint32_t startMs_ = 0;
    uint32_t reloadMs_ = 0;
    uint8_t repetition_ = 0;
};

const char* seriesEngineStateName(SeriesState state);

} // namespace prestatir
