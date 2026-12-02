#include "ClockSync.h"

#include <limits.h>

namespace prestatir {
namespace {
int64_t signedDifference(uint32_t a, uint32_t b) {
    const uint32_t difference = a - b;
    return difference <= INT32_MAX
        ? static_cast<int64_t>(difference)
        : static_cast<int64_t>(difference) - 0x100000000LL;
}
}

bool estimateClock(uint32_t masterSend, uint32_t peerReceive,
                   uint32_t peerSend, uint32_t masterReceive,
                   uint32_t maxRoundTripMs, ClockEstimate& result) {
    const uint32_t totalMs = masterReceive - masterSend;
    const uint32_t peerProcessingMs = peerSend - peerReceive;
    if (totalMs > INT32_MAX || peerProcessingMs > totalMs) {
        return false;
    }

    const uint32_t roundTripMs = totalMs - peerProcessingMs;
    if (roundTripMs > maxRoundTripMs) {
        return false;
    }

    const int64_t offsetMs = signedDifference(peerReceive - roundTripMs / 2, masterSend);
    result.offsetMs = static_cast<int32_t>(offsetMs);
    result.roundTripMs = roundTripMs;
    return true;
}

uint32_t peerTime(uint32_t masterTime, int32_t offsetMs) {
    return masterTime + static_cast<uint32_t>(offsetMs);
}

} // namespace prestatir
