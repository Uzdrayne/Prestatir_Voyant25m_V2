#pragma once

#include "SeriesEngine.h"

namespace prestatir {

enum class SeriesSessionState : uint8_t {
    Idle,
    Prepared,
    Scheduled,
    Running,
    Finished
};

class SeriesSession {
public:
    bool prepare(uint32_t sessionId, const SeriesConfig& config);
    bool schedule(uint32_t sessionId, uint32_t nowMs, uint32_t localStartMs);
    bool cancel(uint32_t sessionId, uint32_t nowMs);
    bool skipReload(uint32_t sessionId, uint32_t nowMs);
    bool scheduleSkipReload(uint32_t sessionId, uint32_t nowMs, uint32_t atMs);
    bool scheduleStop(uint32_t sessionId, uint32_t nowMs, uint32_t atMs);
    bool stop(uint32_t sessionId, uint32_t nowMs);
    bool reset(uint32_t sessionId, uint32_t nowMs);
    void update(uint32_t nowMs);

    SeriesSessionState state() const { return state_; }
    uint32_t sessionId() const { return sessionId_; }
    uint32_t localStartMs() const { return localStartMs_; }
    const SeriesEngine& engine() const { return engine_; }

private:
    enum class PendingAction : uint8_t { None, SkipReload, Stop };
    bool matches(uint32_t sessionId) const;
    void clear();

    SeriesEngine engine_;
    SeriesConfig config_{defaultReloadMs, 7000, 10000, 1};
    SeriesSessionState state_ = SeriesSessionState::Idle;
    uint32_t sessionId_ = 0;
    uint32_t localStartMs_ = 0;
    PendingAction pendingAction_ = PendingAction::None;
    uint32_t pendingAtMs_ = 0;
};

const char* seriesSessionStateName(SeriesSessionState state);

} // namespace prestatir
