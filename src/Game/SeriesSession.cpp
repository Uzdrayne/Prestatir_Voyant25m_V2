#include "SeriesSession.h"
#include <Sync/Deadline.h>

namespace prestatir {

SeriesStatus SeriesSession::status(uint32_t nowMs) const {
    SeriesStatus result;
    result.config = engine_.config();
    result.sessionId = sessionId_;
    result.startAtMs = localStartMs_;
    result.remainingMs = engine_.remainingMs(nowMs);
    result.state = state_;
    result.phase = engine_.state();
    result.repetition = engine_.repetition();
    return result;
}

bool SeriesSession::prepare(uint32_t sessionId, const SeriesConfig& config) {
    if (sessionId == 0) {
        return false;
    }
    if (state_ == SeriesSessionState::Finished) {
        if (sessionId == sessionId_ || !engine_.reset()) {
            return false;
        }
        clear();
    }
    if (state_ != SeriesSessionState::Idle) {
        return sessionId_ == sessionId && engine_.config() == config;
    }
    if (!engine_.configure(config)) {
        return false;
    }

    sessionId_ = sessionId;
    state_ = SeriesSessionState::Prepared;
    return true;
}

bool SeriesSession::schedule(uint32_t sessionId, uint32_t nowMs, uint32_t localStartMs) {
    update(nowMs);
    if (!matches(sessionId)) {
        return false;
    }
    if (state_ != SeriesSessionState::Prepared) {
        return (state_ == SeriesSessionState::Scheduled
                || state_ == SeriesSessionState::Running
                || state_ == SeriesSessionState::Finished)
            && localStartMs_ == localStartMs;
    }
    if (!engine_.schedule(nowMs, localStartMs)) {
        return false;
    }

    localStartMs_ = localStartMs;
    state_ = SeriesSessionState::Scheduled;
    update(nowMs);
    return true;
}

bool SeriesSession::cancel(uint32_t sessionId, uint32_t nowMs) {
    update(nowMs);
    if (!matches(sessionId)) {
        return state_ == SeriesSessionState::Idle && sessionId != 0;
    }
    if (state_ == SeriesSessionState::Prepared) {
        clear();
        return true;
    }
    // Une série terminée reste affichée en rouge : l'annuler la ramène à l'attente.
    if (state_ == SeriesSessionState::Finished) {
        if (!engine_.reset()) return false;
        clear();
        return true;
    }
    // A started series stays cancellable during reload, before any light shows.
    const bool cancellable = state_ == SeriesSessionState::Scheduled
        || (state_ == SeriesSessionState::Running
            && engine_.state() == SeriesState::Reloading);
    if (!cancellable || !engine_.stop() || !engine_.reset()) {
        return false;
    }
    clear();
    return true;
}

bool SeriesSession::skipReload(uint32_t sessionId, uint32_t nowMs) {
    if (!matches(sessionId)) {
        return false;
    }
    const bool skipped = engine_.skipReload(nowMs);
    update(nowMs);
    return skipped;
}

bool SeriesSession::scheduleSkipReload(uint32_t sessionId, uint32_t nowMs, uint32_t atMs) {
    update(nowMs);
    const uint32_t leadMs = atMs - nowMs;
    if (!matches(sessionId) || !Deadline{atMs}.hasLead(nowMs, 1)) return false;
    if (pendingAction_ != PendingAction::None) {
        return pendingAction_ == PendingAction::SkipReload && pendingAtMs_ == atMs;
    }
    if (state_ != SeriesSessionState::Running || engine_.state() != SeriesState::Reloading
        || leadMs >= engine_.remainingMs(nowMs)) return false;
    pendingAction_ = PendingAction::SkipReload;
    pendingAtMs_ = atMs;
    return true;
}

bool SeriesSession::scheduleStop(uint32_t sessionId, uint32_t nowMs, uint32_t atMs) {
    update(nowMs);
    if (!matches(sessionId) || !Deadline{atMs}.hasLead(nowMs, 1)) return false;
    if (pendingAction_ != PendingAction::None) {
        return pendingAction_ == PendingAction::Stop && pendingAtMs_ == atMs;
    }
    if (state_ != SeriesSessionState::Scheduled && state_ != SeriesSessionState::Running) return false;
    pendingAction_ = PendingAction::Stop;
    pendingAtMs_ = atMs;
    return true;
}

bool SeriesSession::stop(uint32_t sessionId, uint32_t nowMs) {
    if (!matches(sessionId)) {
        return false;
    }
    pendingAction_ = PendingAction::None;
    update(nowMs);
    if (state_ == SeriesSessionState::Finished) return true;
    if (!engine_.stop()) return false;
    update(nowMs);
    return true;
}

bool SeriesSession::reset(uint32_t sessionId, uint32_t nowMs) {
    update(nowMs);
    if (!matches(sessionId) || state_ != SeriesSessionState::Finished || !engine_.reset()) {
        return false;
    }
    clear();
    return true;
}

void SeriesSession::update(uint32_t nowMs) {
    if (state_ != SeriesSessionState::Scheduled && state_ != SeriesSessionState::Running) {
        return;
    }
    if (pendingAction_ != PendingAction::None && Deadline{pendingAtMs_}.reached(nowMs)) {
        const PendingAction action = pendingAction_;
        pendingAction_ = PendingAction::None;
        if (action == PendingAction::SkipReload) {
            engine_.skipReload(pendingAtMs_);
        } else {
            engine_.stop();
        }
    }
    engine_.update(nowMs);
    switch (engine_.state()) {
        case SeriesState::Scheduled:
            state_ = SeriesSessionState::Scheduled;
            break;
        case SeriesState::Reloading:
        case SeriesState::Red:
        case SeriesState::Green:
            state_ = SeriesSessionState::Running;
            break;
        case SeriesState::Finished:
            state_ = SeriesSessionState::Finished;
            pendingAction_ = PendingAction::None;
            break;
        case SeriesState::Idle:
            state_ = SeriesSessionState::Idle;
            break;
    }
}

bool SeriesSession::matches(uint32_t sessionId) const {
    return sessionId != 0 && sessionId_ == sessionId;
}

void SeriesSession::clear() {
    sessionId_ = 0;
    localStartMs_ = 0;
    state_ = SeriesSessionState::Idle;
    pendingAction_ = PendingAction::None;
    pendingAtMs_ = 0;
}

const char* seriesSessionStateName(SeriesSessionState state) {
    switch (state) {
        case SeriesSessionState::Idle: return "idle";
        case SeriesSessionState::Prepared: return "prepared";
        case SeriesSessionState::Scheduled: return "scheduled";
        case SeriesSessionState::Running: return "running";
        case SeriesSessionState::Finished: return "finished";
    }
    return "invalid";
}

} // namespace prestatir
