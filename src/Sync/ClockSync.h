#pragma once

#include <stddef.h>
#include <stdint.h>

namespace prestatir {

constexpr uint32_t clockReadinessMaxAgeMs = 2000;
constexpr uint32_t clockReadinessMaxRoundTripMs = 20;
constexpr uint32_t clockReadinessMaxUncertaintyMs = 8;

struct ClockEstimate {
    int32_t offsetMs;
    uint32_t roundTripMs;
};

struct ClockQuality {
    int32_t offsetMs;
    uint32_t roundTripMs;
    uint32_t uncertaintyMs;
    uint32_t measuredAtMs;
    uint8_t sampleCount;
};

struct ClockDiagnostics {
    uint8_t usable = 0;
    uint8_t expired = 0;
    uint8_t slow = 0;
    uint32_t newestAgeMs = UINT32_MAX;
    uint32_t worstRecentRttMs = 0;
    uint32_t uncertaintyMs = 0;
};

// Timestamps use monotonic 32-bit milliseconds; all measured intervals must be
// shorter than half the clock range.
bool estimateClock(uint32_t masterSend, uint32_t peerReceive,
                   uint32_t peerSend, uint32_t masterReceive,
                   uint32_t maxRoundTripMs, ClockEstimate& result);

class ClockSyncEstimator {
public:
    static constexpr size_t sampleCapacity = 5;

    bool addSample(uint32_t masterSend, uint32_t peerReceive,
                   uint32_t peerSend, uint32_t masterReceive);
    bool quality(uint32_t nowMs, uint32_t maxAgeMs, uint32_t maxRoundTripMs,
                 uint32_t maxUncertaintyMs, ClockQuality& result,
                 ClockDiagnostics* diagnostics = nullptr) const;

private:
    struct Sample {
        ClockEstimate estimate{};
        uint32_t measuredAtMs = 0;
        bool valid = false;
    };

    Sample samples_[sampleCapacity]{};
    size_t nextSample_ = 0;
};

uint32_t peerTime(uint32_t masterTime, int32_t offsetMs);

} // namespace prestatir
