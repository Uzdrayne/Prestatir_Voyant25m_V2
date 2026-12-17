#include "SeriesCoordinator.h"
#include <Sync/Deadline.h>

namespace prestatir {

namespace {
void setAction(VoyantMessage& message, Action action) {
    switch (action) {
        case Action::Pair: message.type = network::GroupKind::Pair; break;
        case Action::Unpair:
        case Action::Dissolve: message.type = network::GroupKind::Release; break;
        case Action::Identify: message.setCommand(VoyantCommand::Identify); break;
        case Action::GreenOn: message.setCommand(VoyantCommand::GreenOn); break;
        case Action::GreenOff: message.setCommand(VoyantCommand::GreenOff); break;
        case Action::SeriesPrepare: message.setCommand(VoyantCommand::SeriesPrepare); break;
        case Action::SeriesCancel: message.setCommand(VoyantCommand::SeriesCancel); break;
        case Action::SeriesStart: message.setCommand(VoyantCommand::SeriesStart); break;
        case Action::SeriesSkipReload: message.setCommand(VoyantCommand::SeriesSkipReload); break;
        case Action::SeriesStop: message.setCommand(VoyantCommand::SeriesStop); break;
        case Action::SeriesRecover: message.setCommand(VoyantCommand::SeriesAbort); break;
        case Action::Create: break;
    }
}
}

template<class Config>
bool SeriesCoordinator<Config>::memberPowerReady(const GroupMember& member) const {
    const auto* peer = this->roster_.peerFor(member);
    return peer && batteryReady(peer->battery);
}

template<class Config>
void SeriesCoordinator<Config>::onGroupLeft(uint32_t nowMs) {
    setOutput(Output::Waiting);
    resetParticipant(nowMs);
    reports_.clear();
    activeSessionId_ = 0;
    seriesPreparedConfirmed_ = false;
    clearUncertainty();
    pendingSeriesStops_.clear();
}

template<class Config>
void SeriesCoordinator<Config>::onProgress(const MacAddress& source, const VoyantMessage& message,
                                           uint32_t receivedMs) {
    reports_.observe(*this, source, message, receivedMs);
}

template<class Config>
SeriesReport SeriesCoordinator<Config>::participantReport(const MacAddress& mac, uint32_t nowMs) const {
    if (mac == this->self_) return localReport();
    if (const auto* progress = reports_.current(*this, mac, nowMs)) {
        const auto& p = *progress;
        if (p.stage > static_cast<uint8_t>(SeriesSessionState::Finished)
            || p.phase > static_cast<uint8_t>(SeriesState::Finished)) return {};
        SeriesReport report;
        report.sessionId = p.context;
        report.state = static_cast<SeriesSessionState>(p.stage);
        report.phase = static_cast<SeriesState>(p.phase);
        if ((report.state == SeriesSessionState::Idle) != (report.sessionId == 0)) return {};
        switch (report.state) {
            case SeriesSessionState::Idle:
            case SeriesSessionState::Prepared:
                if (report.phase != SeriesState::Idle) return {};
                break;
            case SeriesSessionState::Scheduled:
                if (report.phase != SeriesState::Scheduled) return {};
                break;
            case SeriesSessionState::Running:
                if (report.phase != SeriesState::Reloading && report.phase != SeriesState::Red
                    && report.phase != SeriesState::Green) return {};
                break;
            case SeriesSessionState::Finished:
                if (report.phase != SeriesState::Finished) return {};
                break;
        }
        if (report.sessionId && report.sessionId != currentSessionId()) return {};
        report.quality = ReportQuality::Current;
        return report;
    }
    return {};
}

template<class Config>
SeriesReport SeriesCoordinator<Config>::groupReport(uint32_t nowMs) const {
    auto result = localReport();
    for (const auto& member : this->roster_.members) {
        if (!member.used) continue;
        const auto next = participantReport(member.mac, nowMs);
        if (next.quality == ReportQuality::Unknown) return {};
        if (result.quality == ReportQuality::Unknown) result = next;
        else if (next.sessionId != result.sessionId || next.state != result.state || next.phase != result.phase) {
            result = SeriesReport{};
            result.quality = ReportQuality::Divergent;
        }
    }
    return result;
}

template<class Config>
uint32_t SeriesCoordinator<Config>::currentSessionId() const {
    return Config::localParticipant ? localReport().sessionId : activeSessionId_;
}

template<class Config>
bool SeriesCoordinator<Config>::canReplaceSession(uint32_t nowMs) const {
    const auto report = groupReport(nowMs);
    return report.quality == ReportQuality::Current
        && (report.state == SeriesSessionState::Finished || report.state == SeriesSessionState::Idle);
}

template<class Config>
void SeriesCoordinator<Config>::update(uint32_t nowMs) {
    const auto state = localReport().state;
    const bool mayLeave = state != SeriesSessionState::Scheduled && state != SeriesSessionState::Running;
    updateParticipant(nowMs);
    this->updateEndpoint(nowMs, mayLeave, battery_);
    if (operation_.running) {
        if (operation_.retryDue(nowMs)) sendOperation();
        if (operation_.running) finishOperation(nowMs);
    }
    if (!operation_.running) retryPendingSeriesStops(nowMs);
}

template<class Config>
bool SeriesCoordinator<Config>::canForgetPeer(const MacAddress& mac) const {
    if (!Endpoint::canForgetPeer(mac)) return false;
    if (pendingSeriesStops_.contains(mac)) return false;
    if (operation_.running) {
        for (size_t i = 0; i < operation_.count; ++i) {
            if (operation_.targets[i].mac == mac) return false;
        }
    }
    return true;
}

template<class Config>
void SeriesCoordinator<Config>::initOperation(Action action, uint32_t requestId) {
    operation_ = VoyantOperation{};
    operation_.requestId = requestId;
    operation_.action = action;
    operation_.sequence = this->nextSequence();
    operation_.group = this->group();
}

template<class Config>
void SeriesCoordinator<Config>::selectGroupTargets(Confirmation localConfirmation) {
    operation_.count = this->selectTargets(operation_.targets);
    if (Config::localParticipant) operation_.targets[0].confirmation = localConfirmation;
}

template<class Config>
Result SeriesCoordinator<Config>::execute(const VoyantRequest& request, uint32_t nowMs) {
    if (operation_.running) return Result::Busy;
    const auto id = request.requestId;
    switch (request.action) {
        case Action::SeriesPrepare:
            if (++lastSessionId_ == 0) ++lastSessionId_;
            prepareSeries(lastSessionId_, request.seriesConfig, id, nowMs);
            break;
        case Action::SeriesCancel: cancelSeries(currentSessionId(), id, nowMs); break;
        case Action::SeriesStart: startSeries(id, nowMs); break;
        case Action::SeriesSkipReload: skipSeriesReload(id, nowMs); break;
        case Action::SeriesStop: stopSeries(id, nowMs); break;
        case Action::SeriesRecover: recoverSeries(id, nowMs); break;
        default: execute(request.action, request.target, id, nowMs); break;
    }
    return operation_.result;
}

template<class Config>
void SeriesCoordinator<Config>::execute(Action action, const MacAddress& target, uint32_t requestId, uint32_t nowMs) {
    initOperation(action, requestId);
    if (!Config::enabled || seriesUncertain_ || (!batteryReady(battery_) && action != Action::Unpair
        && action != Action::Dissolve && action != Action::GreenOff)) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (action == Action::SeriesPrepare || action == Action::SeriesCancel
        || action == Action::SeriesStart || action == Action::SeriesSkipReload
        || action == Action::SeriesStop || action == Action::SeriesRecover) {
        operation_.result = Result::Invalid;
        return;
    }
    if (this->role() == Role::Follower) {
        operation_.result = Result::Busy;
        return;
    }
    if (auto* local = participant()) {
        if (local->state() == SeriesSessionState::Finished) local->reset(local->sessionId(), nowMs);
    } else if (activeSessionId_) {
        if (!canReplaceSession(nowMs)) {
            operation_.result = Result::Busy;
            return;
        }
        activeSessionId_ = 0;
        reports_.requireRequest(0);
    }
    if (localReport().state != SeriesSessionState::Idle) {
        operation_.result = Result::Busy;
        return;
    }
    if (action == Action::Create) {
        operation_.result = this->createGroup(operation_.sequence);
        return;
    }
    if (action == Action::Identify) {
        operation_.result = this->selectStandaloneTarget(operation_, target, nowMs);
        if (operation_.result != Result::Ok) return;
        if (target == this->self_) identify(nowMs);
    } else {
        if (this->role() != Role::Leader) {
            operation_.result = Result::NotMember;
            return;
        }
        if (action == Action::Pair || action == Action::Unpair) {
            operation_.result = this->selectMembershipTarget(operation_, target, action == Action::Pair, nowMs);
            if (!operation_.count) return;
        } else {
            if (action == Action::GreenOn) {
                for (const auto& member : this->roster_.members) {
                    if (member.used && !this->memberReachable(member, nowMs)) {
                        operation_.result = Result::Unavailable;
                        return;
                    }
                }
            }
            setOutput(action == Action::GreenOn ? Output::Green : Output::Off);
            selectGroupTargets(Confirmation::Confirmed);
            if (!operation_.count && action != Action::Dissolve) {
                operation_.result = Result::Unavailable;
                return;
            }
        }
    }
    startOperation(nowMs);
}

template<class Config>
bool SeriesCoordinator<Config>::qualifyMember(const GroupMember& member, uint32_t nowMs, ClockQuality& quality) {
    ClockDiagnostics* diagnostics = nullptr;
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    ClockDiagnostics sampleStats;
    diagnostics = &sampleStats;
    operation_.probes = this->probes_;
#endif
    const char* reason = nullptr;
    if (!member.paired) reason = "unpaired";
    else if (!this->memberReachable(member, nowMs)) reason = "unreachable";
    else if (operation_.action != Action::SeriesStop && !memberPowerReady(member)) reason = "power";
    else if (!this->clockQuality(member, nowMs, quality, diagnostics)) {
        reason = diagnostics && diagnostics->usable >= ClockSyncEstimator::minimumSamples
            ? "uncertainty" : "samples";
    }
    if (!reason) return true;
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    operation_.refusedMember = member.mac;
    operation_.refusal = reason;
    operation_.clockDiagnostics = sampleStats;
#endif
    return false;
}

template<class Config>
void SeriesCoordinator<Config>::prepareSeries(uint32_t sessionId, const SeriesConfig& config,
                                    uint32_t requestId, uint32_t nowMs) {
    initOperation(Action::SeriesPrepare, requestId);
    operation_.sessionId = sessionId;
    operation_.seriesConfig = config;

    if (seriesUncertain_ || !batteryReady(battery_)) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (this->role() != Role::Leader || sessionId == 0) {
        operation_.result = this->role() == Role::Leader ? Result::Invalid : Result::NotMember;
        return;
    }
    if (!this->roster_.hasMembers() && !Config::localParticipant) {
        operation_.result = Result::Unavailable;
        return;
    }
    for (const auto& member : this->roster_.members) {
        ClockQuality quality{};
        if (member.used && !qualifyMember(member, nowMs, quality)) {
            operation_.result = Result::Unavailable;
            return;
        }
    }
    if (!SeriesEngine::validConfig(config)) {
        operation_.result = Result::Invalid;
        return;
    }
    if (auto* local = participant()) {
        if (!local->prepare(sessionId, config)) {
            operation_.result = Result::Busy;
            return;
        }
    } else if (activeSessionId_ && !canReplaceSession(nowMs)) {
        operation_.result = Result::Busy;
        return;
    }
    activeSessionId_ = sessionId;
    seriesPreparedConfirmed_ = false;
    uncertainSessionId_ = sessionId;
    setOutput(Output::Waiting);

    selectGroupTargets(Confirmation::Confirmed);
    startOperation(nowMs);
}

template<class Config>
void SeriesCoordinator<Config>::startSeries(uint32_t requestId, uint32_t nowMs) {
    initOperation(Action::SeriesStart, requestId);
    operation_.sessionId = currentSessionId();

    if (seriesUncertain_ || !batteryReady(battery_)) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (this->role() != Role::Leader) {
        operation_.result = Result::NotMember;
        return;
    }
    const auto report = Config::localParticipant ? localReport() : groupReport(nowMs);
    if (!seriesPreparedConfirmed_ || report.quality != ReportQuality::Current
        || report.state != SeriesSessionState::Prepared
        || operation_.sessionId == 0) {
        operation_.result = Result::Busy;
        return;
    }

    scheduleSeriesAction(nowMs);
}

template<class Config>
bool SeriesCoordinator<Config>::scheduleSeriesAction(uint32_t nowMs) {
    if (operation_.action != Action::SeriesStop && !batteryReady(battery_)) {
        operation_.result = Result::Unavailable;
        return false;
    }
    const Deadline deadline{nowMs + seriesStartLeadMs};
    operation_.startAtMs = deadline.atMs;
    ClockQuality qualities[Endpoint::remoteCount]{};
    for (size_t i = 0; i < this->remoteCount; ++i) {
        const auto& member = this->roster_.members[i];
        if (member.used && !qualifyMember(member, nowMs, qualities[i])) {
            operation_.result = Result::Unavailable;
            return false;
        }
    }

    if (auto* local = participant()) {
        const bool scheduled = operation_.action == Action::SeriesStart
            ? local->schedule(operation_.sessionId, nowMs, operation_.startAtMs)
            : operation_.action == Action::SeriesSkipReload
                ? local->scheduleSkipReload(operation_.sessionId, nowMs, operation_.startAtMs)
                : local->scheduleStop(operation_.sessionId, nowMs, operation_.startAtMs);
        if (!scheduled) {
            operation_.result = Result::Busy;
            return false;
        }
    }
    operation_.scheduled = true;
    seriesPreparedConfirmed_ = false;
    uncertainSessionId_ = operation_.sessionId;
    setOutput(Output::Waiting);
    operation_.count = this->selectScheduledTargets(operation_.targets, deadline, qualities);
    if (Config::localParticipant) operation_.targets[0].confirmation = Confirmation::Confirmed;
    startOperation(nowMs);
    return true;
}

template<class Config>
void SeriesCoordinator<Config>::cancelSeries(uint32_t sessionId, uint32_t requestId, uint32_t nowMs) {
    initOperation(Action::SeriesCancel, requestId);
    operation_.sessionId = sessionId;

    if (seriesUncertain_) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (this->role() != Role::Leader || sessionId == 0) {
        operation_.result = this->role() == Role::Leader ? Result::Invalid : Result::NotMember;
        return;
    }
    if (participant() && !participant()->cancel(sessionId, nowMs)) {
        operation_.result = Result::Busy;
        return;
    }
    seriesPreparedConfirmed_ = false;
    uncertainSessionId_ = 0;

    selectGroupTargets(Confirmation::Confirmed);
    startOperation(nowMs);
}

template<class Config>
void SeriesCoordinator<Config>::skipSeriesReload(uint32_t requestId, uint32_t nowMs) {
    initOperation(Action::SeriesSkipReload, requestId);
    operation_.sessionId = currentSessionId();

    if (seriesUncertain_) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (this->role() != Role::Leader) {
        operation_.result = Result::NotMember;
        return;
    }
    const auto report = Config::localParticipant ? localReport() : groupReport(nowMs);
    if (!operation_.sessionId || report.quality != ReportQuality::Current
        || report.state != SeriesSessionState::Running || report.phase != SeriesState::Reloading) {
        operation_.result = Result::Busy;
        return;
    }
    scheduleSeriesAction(nowMs);
}

template<class Config>
void SeriesCoordinator<Config>::stopSeries(uint32_t requestId, uint32_t nowMs) {
    initOperation(Action::SeriesStop, requestId);
    operation_.sessionId = currentSessionId();
    if (operation_.sessionId == 0) operation_.sessionId = uncertainSessionId_;

    if (this->role() != Role::Leader) {
        operation_.result = Result::NotMember;
        return;
    }
    if (operation_.sessionId == 0) {
        operation_.result = Result::Busy;
        return;
    }
    const auto report = Config::localParticipant ? localReport() : groupReport(nowMs);
    if (!seriesUncertain_ && report.quality == ReportQuality::Current
        && (report.state == SeriesSessionState::Running || report.state == SeriesSessionState::Scheduled)) {
        if (scheduleSeriesAction(nowMs)) return;
        // A Stop must still reach available targets if clock qualification fails.
        operation_.scheduled = true;
        selectGroupTargets(Confirmation::Pending);
        startSeriesRollback(nowMs);
        return;
    }
    if (auto* local = participant()) {
        const auto state = local->state();
        if ((state == SeriesSessionState::Prepared && !local->cancel(operation_.sessionId, nowMs))
            || ((state == SeriesSessionState::Running || state == SeriesSessionState::Scheduled)
                && !local->stop(operation_.sessionId, nowMs))) {
            operation_.result = Result::Busy;
            return;
        }
    }

    seriesPreparedConfirmed_ = false;
    setOutput(Output::Waiting);
    selectGroupTargets(Confirmation::Confirmed);
    startOperation(nowMs);
}

template<class Config>
bool SeriesCoordinator<Config>::seriesRecoveryAvailable(uint32_t nowMs) const {
    if (this->role() != Role::Leader || operation_.running
        || (currentSessionId() == 0 && uncertainSessionId_ == 0)) return false;
    bool needed = seriesUncertain_;
    for (const auto& member : this->roster_.members) {
        if (!member.used) continue;
        const auto* peer = this->recoveryPeer(member, nowMs);
        if (!peer) return false;
        if (peer->boot != member.boot || !member.paired || peer->role == Role::Free) needed = true;
    }
    return needed;
}

template<class Config>
void SeriesCoordinator<Config>::recoverSeries(uint32_t requestId, uint32_t nowMs) {
    const bool available = seriesRecoveryAvailable(nowMs);
    initOperation(Action::SeriesRecover, requestId);
    operation_.sessionId = currentSessionId() ? currentSessionId() : uncertainSessionId_;
    if (!available) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (!abortSeries(operation_.sessionId, nowMs)) {
        operation_.result = Result::Busy;
        return;
    }
    seriesPreparedConfirmed_ = false;
    seriesUncertain_ = true;
    seriesStopUncertain_ = false;
    uncertainSessionId_ = operation_.sessionId;
    pendingSeriesStops_.clear();
    setOutput(Output::Waiting);
    operation_.result = this->selectRecoveryTargets(operation_, nowMs);
    if (operation_.result != Result::Ok) return;
    startOperation(nowMs);
}

template<class Config>
bool SeriesCoordinator<Config>::synchronizeClocks(uint32_t nowMs, ClockPoll poll) {
    return !seriesUncertain_ && this->sendClockProbes(nowMs, poll, operation_.blocksClock());
}

template<class Config>
void SeriesCoordinator<Config>::startOperation(uint32_t nowMs) {
    sendRound(nowMs);
    finishOperation(nowMs);
}

template<class Config>
void SeriesCoordinator<Config>::sendRound(uint32_t nowMs) {
    if (operation_.sessionId) reports_.requireRequest(operation_.sequence);
    VoyantMessage message;
    setAction(message, operation_.action);
    const auto* route = message.type == network::GroupKind::Command ? VoyantGroupCodec::route(message.command) : nullptr;
    const bool immediateStop = operation_.action == Action::SeriesStop && !operation_.scheduled;
    operation_.startRound(nowMs, route && !immediateStop ? route->phase : network::GroupPhase::Command);
    sendOperation();
}

template<class Config>
void SeriesCoordinator<Config>::sendOperation() {
    operation_.sendPending([this](const CommandTarget& target) {
        VoyantMessage message;
        if (operation_.rollingBack) {
            message.setCommand(operation_.scheduled ? VoyantCommand::SeriesAbort : VoyantCommand::SeriesCancel);
        } else if (operation_.action == Action::SeriesStop && !operation_.scheduled) {
            message.setCommand(VoyantCommand::SeriesAbort);
        } else if (operation_.action == Action::SeriesRecover && operation_.recoveryPairing
                   && target.recoveryPairRequired) {
            message.type = network::GroupKind::Pair;
        } else {
            setAction(message, operation_.action);
        }
        if (message.type == network::GroupKind::Command && VoyantProtocol::needsSession(message.command)) {
            message.sessionId = operation_.sessionId;
        }
        if (operation_.scheduled && !operation_.rollingBack) {
            message.startAtMs = target.startAtMs;
        }
        if (operation_.action == Action::SeriesPrepare || operation_.action == Action::SeriesStart) {
            message.seriesConfig = operation_.seriesConfig;
        }
        if (operation_.action == Action::SeriesPrepare) {
            message.redPercent = ownRedPercent_;
            message.greenPercent = ownGreenPercent_;
        }
        this->sendRequest(target.mac, target.boot, operation_.group, operation_.sequence, message);
    });
}

template<class Config>
void SeriesCoordinator<Config>::applyMembershipAck(const CommandTarget& target) {
    const bool recovery = operation_.action == Action::SeriesRecover
        && operation_.recoveryPairing && target.recoveryPairRequired;
    if (operation_.action == Action::Pair || recovery) {
        this->membershipAck(target.mac, target.boot, true, target.result, recovery);
    } else if (operation_.action == Action::Unpair || operation_.action == Action::Dissolve) {
        this->membershipAck(target.mac, target.boot, false, target.result);
        if (!this->roster_.findMember(target.mac)) reports_.forget(target.mac);
    }
}

template<class Config>
void SeriesCoordinator<Config>::clearUncertainty() {
    seriesUncertain_ = false;
    seriesStopUncertain_ = false;
    uncertainSessionId_ = 0;
}

template<class Config>
void SeriesCoordinator<Config>::finishStop(uint32_t nowMs, bool rollback) {
    if (operation_.confirmed(rollback)) {
        pendingSeriesStops_.clear();
        clearUncertainty();
        return;
    }
    seriesStopUncertain_ = seriesUncertain_ = true;
    uncertainSessionId_ = operation_.sessionId;
    if (!rollback) operation_.result = operation_.lastResult(operation_.result);
    pendingSeriesStops_.track(operation_, operation_.sessionId, rollback, nowMs);
}

template<class Config>
void SeriesCoordinator<Config>::finishOperation(uint32_t nowMs) {
    if (operation_.action == Action::SeriesRecover) {
        finishSeriesRecovery(nowMs);
        return;
    }
    if (operation_.rollingBack) {
        if (operation_.pending()) return;
        operation_.running = false;
        operation_.rollingBack = false;
        operation_.rollbackComplete = operation_.confirmed(true);
        if (operation_.scheduled) {
            finishStop(nowMs, true);
        } else if (!operation_.rollbackComplete) {
            seriesUncertain_ = true;
            uncertainSessionId_ = operation_.sessionId;
        } else {
            activeSessionId_ = 0;
            reports_.requireRequest(0);
            clearUncertainty();
        }
        return;
    }

    // Scheduled commands must be cancelled on the first failure, before the deadline.
    const auto* failure = operation_.firstFailure();
    if (operation_.scheduled && failure) {
        operation_.result = failure->result;
        startSeriesRollback(nowMs);
        return;
    }
    if (operation_.pending()) return;
    if (operation_.scheduled && !Deadline{operation_.startAtMs}.reached(nowMs)) return;
    if (operation_.action == Action::SeriesSkipReload) {
        operation_.running = false;
        if (failure) {
            operation_.result = failure->result;
            seriesUncertain_ = true;
            uncertainSessionId_ = operation_.sessionId;
        }
        return;
    }
    if (operation_.action == Action::SeriesStop) {
        operation_.running = false;
        finishStop(nowMs, false);
        return;
    }
    if (failure && (operation_.action == Action::SeriesPrepare || operation_.action == Action::SeriesStart)) {
        operation_.result = failure->result;
        startSeriesRollback(nowMs);
        return;
    }

    operation_.running = false;
    if (operation_.action == Action::SeriesPrepare) {
        seriesPreparedConfirmed_ = true;
    }
    operation_.result = operation_.lastResult(operation_.result);
    if (operation_.action == Action::SeriesCancel && operation_.result == Result::Ok) {
        activeSessionId_ = 0;
    }
    if (operation_.action == Action::Dissolve && this->leaveGroup()) {
        onGroupLeft(nowMs);
    }
}

template<class Config>
void SeriesCoordinator<Config>::finishSeriesRecovery(uint32_t nowMs) {
    if (operation_.pending()) return;
    for (size_t i = 0; i < operation_.count; ++i) {
        const auto& target = operation_.targets[i];
        if (target.confirmation != Confirmation::Confirmed) {
            operation_.result = target.result;
            operation_.running = false;
            return;
        }
        if (target.mac == this->self_) continue;
        const auto* peer = this->roster_.findPeer(target.mac);
        if (!peer || peer->boot != target.boot || !peer->compatible
            || nowMs - peer->lastSeenMs >= this->peerExpiryMs) {
            operation_.result = Result::Unavailable;
            operation_.running = false;
            return;
        }
    }
    if (operation_.recoveryPairing) {
        operation_.recoveryPairing = false;
        // Pair ACKs must never count as stop ACKs, including delayed duplicates.
        operation_.sequence = this->nextSequence();
        for (size_t i = Endpoint::localCount; i < operation_.count; ++i) {
            operation_.targets[i].confirmation = Confirmation::Pending;
        }
        sendRound(nowMs);
        return;
    }
    operation_.running = false;
    clearUncertainty();
}

template<class Config>
void SeriesCoordinator<Config>::startSeriesRollback(uint32_t nowMs) {
    seriesPreparedConfirmed_ = false;
    uncertainSessionId_ = operation_.sessionId;
    operation_.rollbackAttempted = true;
    operation_.rollbackComplete = false;
    const bool cancelled = !participant() || (operation_.scheduled ? abortSeries(operation_.sessionId, nowMs)
                                               : participant()->cancel(operation_.sessionId, nowMs));
    const auto policy = operation_.scheduled || operation_.action == Action::SeriesStart
        ? network::Compensation::All : network::Compensation::ExceptRejected;
    operation_.compensate(this->nextSequence(), policy, this->self_, cancelled ? Result::Ok : Result::Busy);
    startOperation(nowMs);
}

template<class Config>
bool SeriesCoordinator<Config>::abortSeries(uint32_t sessionId, uint32_t nowMs) {
    auto* local = participant();
    if (!local || local->state() == SeriesSessionState::Idle) return true;
    if (local->sessionId() != sessionId) return false;
    // Une série terminée n'est pas ramenée à l'attente par une récupération : elle reste en rouge.
    const bool stopped = (local->state() != SeriesSessionState::Finished && local->cancel(sessionId, nowMs))
        || local->stop(sessionId, nowMs);
    if (stopped) {
        setOutput(Output::Waiting);
    }
    return stopped;
}

template<class Config>
void SeriesCoordinator<Config>::retryPendingSeriesStops(uint32_t nowMs) {
    if (!seriesStopUncertain_) return;
    pendingSeriesStops_.retry(*this, nowMs, [this](const MacAddress& mac, uint32_t boot, uint32_t group,
                                                   uint32_t sequence, uint32_t session) {
        VoyantMessage message;
        message.setCommand(VoyantCommand::SeriesAbort);
        message.sessionId = session;
        this->sendRequest(mac, boot, group, sequence, message);
    });
}

template<class Config>
void SeriesCoordinator<Config>::resolvePendingSeriesStop(const MacAddress& source,
                                              const VoyantMessage& message, Result result) {
    bool rollback = false;
    if (!pendingSeriesStops_.settle(operation_, operation_.sessionId, source, message.boot, message.group,
                                     message.sequence, result, rollback)) return;
    if (rollback) operation_.rollbackComplete = true;
    else operation_.result = Result::Ok;
    clearUncertainty();
}

template<class Config>
void SeriesCoordinator<Config>::onAcknowledgement(const MacAddress& source, const VoyantMessage& message,
                                         uint32_t nowMs) {
    if (operation_.overdue(nowMs)) update(nowMs);
    const auto result = static_cast<Result>(message.value);
    if (const auto* target = operation_.acknowledge(source, message.boot, message.group, message.sequence, result)) {
        if (!operation_.rollingBack) applyMembershipAck(*target);
        finishOperation(nowMs);
    } else {
        resolvePendingSeriesStop(source, message, result);
    }
}

template<class Config>
void SeriesCoordinator<Config>::setBrightness(uint8_t redPercent, uint8_t greenPercent) {
    ownRedPercent_ = redPercent;
    ownGreenPercent_ = greenPercent;
}

template class SeriesCoordinator<VoyantGroupConfig>;
#ifndef ARDUINO
template class SeriesCoordinator<ExternalGroupConfig>;
#endif

} // namespace prestatir
