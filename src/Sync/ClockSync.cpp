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

bool ClockSyncEstimator::addSample(uint32_t masterSend, uint32_t peerReceive,
                                   uint32_t peerSend, uint32_t masterReceive) {
    ClockEstimate estimate{};
    if (!estimateClock(masterSend, peerReceive, peerSend, masterReceive,
                       INT32_MAX, estimate)) {
        return false;
    }

    Sample& sample = samples_[nextSample_];
    sample.estimate = estimate;
    sample.measuredAtMs = masterReceive;
    sample.valid = true;
    nextSample_ = (nextSample_ + 1) % sampleCapacity;
    return true;
}

bool ClockSyncEstimator::quality(uint32_t nowMs, uint32_t maxAgeMs,
                                 uint32_t maxRoundTripMs, uint32_t maxUncertaintyMs,
                                 ClockQuality& result, ClockDiagnostics* diagnostics) const {
    if (diagnostics) *diagnostics = ClockDiagnostics{};
    Sample usable[sampleCapacity]{};
    size_t usableCount = 0;
    Sample best{};
    bool hasBest = false;
    for (const auto& sample : samples_) {
        if (!sample.valid) continue;
        const uint32_t age = nowMs - sample.measuredAtMs;
        if (diagnostics && age < diagnostics->newestAgeMs) diagnostics->newestAgeMs = age;
        if (age > maxAgeMs) {
            if (diagnostics) ++diagnostics->expired;
            continue;
        }
        if (diagnostics && sample.estimate.roundTripMs > diagnostics->worstRecentRttMs) {
            diagnostics->worstRecentRttMs = sample.estimate.roundTripMs;
        }
        if (sample.estimate.roundTripMs > maxRoundTripMs) {
            if (diagnostics) ++diagnostics->slow;
            continue;
        }
        usable[usableCount++] = sample;
        if (!hasBest || sample.estimate.roundTripMs < best.estimate.roundTripMs) {
            best = sample;
            hasBest = true;
        }
    }
    if (diagnostics) diagnostics->usable = static_cast<uint8_t>(usableCount);
    if (usableCount < 3) {
        return false;
    }

    for (size_t i = 1; i < usableCount; ++i) {
        const Sample item = usable[i];
        size_t position = i;
        while (position > 0 && usable[position - 1].estimate.offsetMs > item.estimate.offsetMs) {
            usable[position] = usable[position - 1];
            --position;
        }
        usable[position] = item;
    }

    const int64_t lower = usable[(usableCount - 1) / 2].estimate.offsetMs;
    const int64_t upper = usable[usableCount / 2].estimate.offsetMs;
    const int32_t medianOffset = static_cast<int32_t>((lower + upper) / 2);
    uint64_t maxDeviation = 0;
    for (size_t i = 0; i < usableCount; ++i) {
        const int64_t deviation = static_cast<int64_t>(usable[i].estimate.offsetMs) - medianOffset;
        const uint64_t magnitude = static_cast<uint64_t>(deviation < 0 ? -deviation : deviation);
        if (magnitude > maxDeviation) {
            maxDeviation = magnitude;
        }
    }

    const uint64_t uncertainty = maxDeviation + (best.estimate.roundTripMs + 1u) / 2u;
    if (diagnostics) diagnostics->uncertaintyMs = uncertainty > UINT32_MAX
        ? UINT32_MAX : static_cast<uint32_t>(uncertainty);
    if (uncertainty > maxUncertaintyMs) {
        return false;
    }

    result.offsetMs = medianOffset;
    result.roundTripMs = best.estimate.roundTripMs;
    result.uncertaintyMs = static_cast<uint32_t>(uncertainty);
    result.measuredAtMs = best.measuredAtMs;
    result.sampleCount = static_cast<uint8_t>(usableCount);
    return true;
}

} // namespace prestatir
