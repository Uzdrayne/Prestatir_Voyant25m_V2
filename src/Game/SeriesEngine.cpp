#include "SeriesEngine.h"
#include <Sync/Deadline.h>

#include <limits.h>

namespace prestatir {

bool SeriesEngine::validConfig(const SeriesConfig& config) {
    if (config.greenMs == 0 || config.repetitions == 0) {
        return false;
    }

    const uint64_t cycleMs = static_cast<uint64_t>(config.redMs) + config.greenMs;
    const uint64_t totalMs = static_cast<uint64_t>(config.reloadMs)
                           + cycleMs * config.repetitions;
    return totalMs <= INT32_MAX;
}

bool SeriesEngine::configure(const SeriesConfig& config) {
    if (state_ != SeriesState::Idle || !validConfig(config)) return false;
    config_ = config;
    return true;
}

bool SeriesEngine::schedule(uint32_t nowMs, uint32_t startMs) {
    if (state_ != SeriesState::Idle || !Deadline{startMs}.hasLead(nowMs, 0)) {
        return false;
    }

    startMs_ = startMs;
    reloadMs_ = config_.reloadMs;
    repetition_ = 0;
    state_ = SeriesState::Scheduled;
    update(nowMs);
    return true;
}

bool SeriesEngine::skipReload(uint32_t nowMs) {
    update(nowMs);
    if (state_ != SeriesState::Reloading) {
        return false;
    }

    startMs_ = nowMs;
    reloadMs_ = 0;
    update(nowMs);
    return true;
}

bool SeriesEngine::stop() {
    if (state_ == SeriesState::Idle || state_ == SeriesState::Finished) {
        return false;
    }

    state_ = SeriesState::Finished;
    return true;
}

bool SeriesEngine::reset() {
    if (state_ != SeriesState::Finished && state_ != SeriesState::Idle) {
        return false;
    }

    state_ = SeriesState::Idle;
    repetition_ = 0;
    return true;
}

void SeriesEngine::update(uint32_t nowMs) {
    if (state_ == SeriesState::Idle || state_ == SeriesState::Finished) {
        return;
    }

    const uint32_t elapsedMs = nowMs - startMs_;
    if (elapsedMs > INT32_MAX) {
        return;
    }
    if (elapsedMs < reloadMs_) {
        state_ = SeriesState::Reloading;
        repetition_ = 1;
        return;
    }

    const uint32_t cycleMs = config_.redMs + config_.greenMs;
    const uint32_t seriesElapsedMs = elapsedMs - reloadMs_;
    const uint32_t completed = seriesElapsedMs / cycleMs;
    if (completed >= config_.repetitions) {
        repetition_ = config_.repetitions;
        state_ = SeriesState::Finished;
        return;
    }

    repetition_ = static_cast<uint8_t>(completed + 1);
    state_ = seriesElapsedMs % cycleMs < config_.redMs
        ? SeriesState::Red
        : SeriesState::Green;
}

uint32_t SeriesEngine::remainingMs(uint32_t nowMs) const {
    if (state_ == SeriesState::Scheduled) {
        return Deadline{startMs_}.remaining(nowMs);
    }

    if (state_ == SeriesState::Reloading) {
        const uint32_t elapsedMs = nowMs - startMs_;
        return elapsedMs <= INT32_MAX && elapsedMs < reloadMs_
            ? reloadMs_ - elapsedMs : 0;
    }

    if (state_ != SeriesState::Red && state_ != SeriesState::Green) {
        return 0;
    }

    const uint32_t elapsedMs = nowMs - startMs_;
    const uint32_t cycleMs = config_.redMs + config_.greenMs;
    if (elapsedMs > INT32_MAX || elapsedMs < reloadMs_ || cycleMs == 0) {
        return 0;
    }
    const uint32_t cyclePositionMs = (elapsedMs - reloadMs_) % cycleMs;
    if (state_ == SeriesState::Red) {
        return cyclePositionMs < config_.redMs
            ? config_.redMs - cyclePositionMs : 0;
    }
    return cyclePositionMs >= config_.redMs
        ? cycleMs - cyclePositionMs : config_.greenMs;
}

const char* seriesEngineStateName(SeriesState state) {
    switch (state) {
        case SeriesState::Idle: return "idle";
        case SeriesState::Scheduled: return "scheduled";
        case SeriesState::Reloading: return "reloading";
        case SeriesState::Red: return "red";
        case SeriesState::Green: return "green";
        case SeriesState::Finished: return "finished";
    }
    return "invalid";
}

} // namespace prestatir
