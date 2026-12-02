#pragma once

#include <stdint.h>

namespace prestatir {

struct ClockEstimate {
    int32_t offsetMs;
    uint32_t roundTripMs;
};

// Timestamps use monotonic 32-bit milliseconds; all measured intervals must be
// shorter than half the clock range.
bool estimateClock(uint32_t masterSend, uint32_t peerReceive,
                   uint32_t peerSend, uint32_t masterReceive,
                   uint32_t maxRoundTripMs, ClockEstimate& result);

uint32_t peerTime(uint32_t masterTime, int32_t offsetMs);

} // namespace prestatir
