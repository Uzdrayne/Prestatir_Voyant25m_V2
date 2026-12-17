#include "VoyantController.h"
#include <Sync/Deadline.h>

namespace prestatir {

network::GroupRequest VoyantController::commandPolicy(const VoyantMessage& message) const {
    using Kind = network::GroupRequest;
    switch (message.type) {
        case MessageType::Identify: return Kind::Standalone;
        case MessageType::SeriesPrepare:
        case MessageType::SeriesCancel: return Kind::MemberWithoutRenewal;
        default: return Kind::Member;
    }
}

namespace {
MessageType messageType(Action action) {
    switch (action) {
        case Action::Pair: return MessageType::Pair;
        case Action::Unpair:
        case Action::Dissolve: return MessageType::Release;
        case Action::Identify: return MessageType::Identify;
        case Action::GreenOn: return MessageType::GreenOn;
        case Action::GreenOff: return MessageType::GreenOff;
        case Action::SeriesPrepare: return MessageType::SeriesPrepare;
        case Action::SeriesCancel: return MessageType::SeriesCancel;
        case Action::SeriesStart: return MessageType::SeriesStart;
        case Action::SeriesSkipReload: return MessageType::SeriesSkipReload;
        case Action::SeriesStop: return MessageType::SeriesStop;
        default: return MessageType::Announcement;
    }
}
}

bool VoyantController::memberPowerReady(const GroupMember& member) const {
    const auto* peer = roster_.peerFor(member);
    return peer && batteryReady(peer->battery);
}

void VoyantController::setBatteryStatus(const BatteryStatus& status, uint32_t nowMs) {
    if (status.state != battery_.state) groupAnnouncement_.request();
    if (status.state == BatteryState::Shutdown && battery_.state != BatteryState::Shutdown) {
        abortSeries(seriesSession_.sessionId(), nowMs);
        seriesPreparedConfirmed_ = false;
        identifying_ = false;
        output_ = Output::Off;
        // Do not turn a local power failure into a group-wide rollback.
        if (operation_.running) {
            for (size_t i = 0; i < operation_.count; ++i) {
                auto& target = operation_.targets[i];
                if (target.mac == self_ || target.confirmation == Confirmation::Pending) {
                    target.confirmation = Confirmation::Unconfirmed;
                    target.result = Result::Unavailable;
                }
            }
            operation_.result = Result::Unavailable;
            operation_.running = false;
        }
    }
    battery_ = status;
}

void VoyantController::onGroupLeft(uint32_t nowMs) {
    const uint32_t sessionId = seriesSession_.sessionId();
    if (seriesSession_.state() == SeriesSessionState::Prepared
        || seriesSession_.state() == SeriesSessionState::Scheduled) {
        if (!seriesSession_.cancel(sessionId, nowMs)) {
            if (seriesSession_.state() == SeriesSessionState::Running) {
                seriesSession_.stop(sessionId, nowMs);
                seriesSession_.reset(sessionId, nowMs);
            } else if (seriesSession_.state() == SeriesSessionState::Finished) {
                seriesSession_.reset(sessionId, nowMs);
            }
        }
    } else if (seriesSession_.state() == SeriesSessionState::Running) {
        seriesSession_.stop(sessionId, nowMs);
        seriesSession_.reset(sessionId, nowMs);
    } else if (seriesSession_.state() == SeriesSessionState::Finished) {
        seriesSession_.reset(sessionId, nowMs);
    }
    output_ = Output::Waiting;
    identifying_ = false;
    groupBrightnessKnown_ = false;
    seriesPreparedConfirmed_ = false;
    seriesUncertain_ = false;
    seriesStopUncertain_ = false;
    uncertainSessionId_ = 0;
    for (auto& pending : pendingSeriesStops_) pending = PendingSeriesStop{};
}

void VoyantController::update(uint32_t nowMs) {
    if (identifying_ && nowMs - identifyStartedMs_ >= 2000) {
        identifying_ = false;
    }
    const bool mayLeave = seriesSession_.state() != SeriesSessionState::Scheduled
        && seriesSession_.state() != SeriesSessionState::Running;
    updateEndpoint(nowMs, mayLeave, battery_);
    if (operation_.running) {
        if (operation_.retryDue(nowMs)) sendOperation();
        if (operation_.running) finishOperation(nowMs);
    }
    seriesSession_.update(nowMs);
    if (!operation_.running) retryPendingSeriesStops(nowMs);
}

bool VoyantController::canForgetPeer(const MacAddress& mac) const {
    if (!GroupEndpoint::canForgetPeer(mac)) return false;
    for (const auto& stop : pendingSeriesStops_) {
        if (stop.used && stop.mac == mac) return false;
    }
    if (operation_.running) {
        for (size_t i = 0; i < operation_.count; ++i) {
            if (operation_.targets[i].mac == mac) return false;
        }
    }
    return true;
}

void VoyantController::initOperation(Action action, uint32_t requestId) {
    // The application admits one web command until its report is complete.
    operation_ = VoyantOperation{};
    operation_.requestId = requestId;
    operation_.action = action;
    operation_.sequence = nextSequence();
    operation_.group = group();
}

void VoyantController::selectGroupTargets(Confirmation localConfirmation) {
    operation_.count = selectTargets(operation_.targets);
    operation_.targets[0].confirmation = localConfirmation;
}

void VoyantController::execute(Action action, const MacAddress& target, uint32_t requestId, uint32_t nowMs) {
    initOperation(action, requestId);
    if (!VoyantGroupConfig::enabled || seriesUncertain_ || (!batteryReady(battery_) && action != Action::Unpair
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
    if (role() == Role::Follower) {
        operation_.result = Result::Busy;
        return;
    }
    if (seriesSession_.state() == SeriesSessionState::Finished) {
        seriesSession_.reset(seriesSession_.sessionId(), nowMs);
    }
    if (seriesSession_.state() != SeriesSessionState::Idle) {
        operation_.result = Result::Busy;
        return;
    }
    if (action == Action::Create) {
        operation_.result = createGroup(operation_.sequence);
        return;
    }
    if (action == Action::Identify) {
        if (target == self_) {
            identifying_ = true;
            identifyStartedMs_ = nowMs;
            operation_.targets[0].mac = self_;
            operation_.targets[0].boot = boot_;
            operation_.targets[0].confirmation = Confirmation::Confirmed;
            operation_.count = 1;
        } else {
            auto* peer = roster_.findPeer(target);
            if (!peer || !peer->boot || nowMs - peer->lastSeenMs >= peerExpiryMs) {
                operation_.result = Result::Unavailable;
                return;
            }
            operation_.targets[0].mac = target;
            operation_.targets[0].boot = peer->boot;
            operation_.count = 1;
            if (peer->role == Role::Free) {
                operation_.group = 0;
            }
        }
    } else {
        if (role() != Role::Leader) {
            operation_.result = Result::NotMember;
            return;
        }
        if (action == Action::Pair || action == Action::Unpair) {
            GroupMember* member;
            operation_.result = selectMember(target, action == Action::Pair, nowMs, member);
            if (!member) return;
            operation_.targets[0].mac = member->mac;
            operation_.targets[0].boot = member->boot;
            operation_.count = 1;
        } else {
            if (action == Action::GreenOn) {
                for (const auto& member : roster_.members) {
                    if (member.used && !memberReachable(member, nowMs)) {
                        operation_.result = Result::Unavailable;
                        return;
                    }
                }
            }
            output_ = action == Action::GreenOn ? Output::Green : Output::Off;
            identifying_ = false;
            selectGroupTargets(Confirmation::Confirmed);
        }
    }
    startOperation(nowMs);
}

bool VoyantController::qualifyMember(const GroupMember& member, uint32_t nowMs, ClockQuality& quality) {
    ClockDiagnostics* diagnostics = nullptr;
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    ClockDiagnostics sampleStats;
    diagnostics = &sampleStats;
    operation_.probes = probes_;
#endif
    const char* reason = nullptr;
    if (!member.paired) reason = "unpaired";
    else if (!memberReachable(member, nowMs)) reason = "unreachable";
    else if (operation_.action != Action::SeriesStop && !memberPowerReady(member)) reason = "power";
    else if (!clockQuality(member, nowMs, quality, diagnostics)) {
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

void VoyantController::prepareSeries(uint32_t sessionId, const SeriesConfig& config,
                                    uint32_t requestId, uint32_t nowMs) {
    initOperation(Action::SeriesPrepare, requestId);
    operation_.sessionId = sessionId;
    operation_.seriesConfig = config;

    if (seriesUncertain_ || !batteryReady(battery_)) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (role() != Role::Leader || sessionId == 0) {
        operation_.result = role() == Role::Leader ? Result::Invalid : Result::NotMember;
        return;
    }
    for (const auto& member : roster_.members) {
        ClockQuality quality{};
        if (member.used && !qualifyMember(member, nowMs, quality)) {
            operation_.result = Result::Unavailable;
            return;
        }
    }
    SeriesEngine validator;
    if (!validator.configure(config)) {
        operation_.result = Result::Invalid;
        return;
    }
    if (!seriesSession_.prepare(sessionId, config)) {
        operation_.result = Result::Busy;
        return;
    }
    seriesPreparedConfirmed_ = false;
    uncertainSessionId_ = sessionId;
    output_ = Output::Waiting;
    identifying_ = false;

    selectGroupTargets(Confirmation::Confirmed);
    startOperation(nowMs);
}

void VoyantController::startSeries(uint32_t requestId, uint32_t nowMs) {
    initOperation(Action::SeriesStart, requestId);
    operation_.sessionId = seriesSession_.sessionId();

    if (seriesUncertain_ || !batteryReady(battery_)) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (role() != Role::Leader) {
        operation_.result = Result::NotMember;
        return;
    }
    if (!seriesPreparedConfirmed_ || seriesSession_.state() != SeriesSessionState::Prepared
        || operation_.sessionId == 0) {
        operation_.result = Result::Busy;
        return;
    }

    scheduleSeriesAction(nowMs);
}

bool VoyantController::scheduleSeriesAction(uint32_t nowMs) {
    if (operation_.action != Action::SeriesStop && !batteryReady(battery_)) {
        operation_.result = Result::Unavailable;
        return false;
    }
    const Deadline deadline{nowMs + seriesStartLeadMs};
    operation_.startAtMs = deadline.atMs;
    ClockQuality qualities[remoteCount]{};
    for (size_t i = 0; i < remoteCount; ++i) {
        const auto& member = roster_.members[i];
        if (member.used && !qualifyMember(member, nowMs, qualities[i])) {
            operation_.result = Result::Unavailable;
            return false;
        }
    }

    const bool scheduled = operation_.action == Action::SeriesStart
        ? seriesSession_.schedule(operation_.sessionId, nowMs, operation_.startAtMs)
        : operation_.action == Action::SeriesSkipReload
            ? seriesSession_.scheduleSkipReload(operation_.sessionId, nowMs, operation_.startAtMs)
            : seriesSession_.scheduleStop(operation_.sessionId, nowMs, operation_.startAtMs);
    if (!scheduled) {
        operation_.result = Result::Busy;
        return false;
    }
    operation_.scheduled = true;
    seriesPreparedConfirmed_ = false;
    uncertainSessionId_ = operation_.sessionId;
    output_ = Output::Waiting;
    identifying_ = false;
    operation_.count = selectScheduledTargets(operation_.targets, deadline, qualities);
    operation_.targets[0].confirmation = Confirmation::Confirmed;
    startOperation(nowMs);
    return true;
}

void VoyantController::cancelSeries(uint32_t sessionId, uint32_t requestId, uint32_t nowMs) {
    initOperation(Action::SeriesCancel, requestId);
    operation_.sessionId = sessionId;

    if (seriesUncertain_) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (role() != Role::Leader || sessionId == 0) {
        operation_.result = role() == Role::Leader ? Result::Invalid : Result::NotMember;
        return;
    }
    if (!seriesSession_.cancel(sessionId, nowMs)) {
        operation_.result = Result::Busy;
        return;
    }
    seriesPreparedConfirmed_ = false;
    uncertainSessionId_ = 0;

    selectGroupTargets(Confirmation::Confirmed);
    startOperation(nowMs);
}

void VoyantController::skipSeriesReload(uint32_t requestId, uint32_t nowMs) {
    initOperation(Action::SeriesSkipReload, requestId);
    operation_.sessionId = seriesSession_.sessionId();

    if (seriesUncertain_) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (role() != Role::Leader) {
        operation_.result = Result::NotMember;
        return;
    }
    if (operation_.sessionId == 0 || seriesSession_.state() != SeriesSessionState::Running
        || seriesSession_.engine().state() != SeriesState::Reloading) {
        operation_.result = Result::Busy;
        return;
    }
    scheduleSeriesAction(nowMs);
}

void VoyantController::stopSeries(uint32_t requestId, uint32_t nowMs) {
    initOperation(Action::SeriesStop, requestId);
    operation_.sessionId = seriesSession_.sessionId();
    if (operation_.sessionId == 0) operation_.sessionId = uncertainSessionId_;

    if (role() != Role::Leader) {
        operation_.result = Result::NotMember;
        return;
    }
    if (operation_.sessionId == 0) {
        operation_.result = Result::Busy;
        return;
    }
    if (!seriesUncertain_ && (seriesSession_.state() == SeriesSessionState::Running
        || seriesSession_.state() == SeriesSessionState::Scheduled)) {
        if (scheduleSeriesAction(nowMs)) return;
        // A Stop must still reach available targets if clock qualification fails.
        operation_.scheduled = true;
        selectGroupTargets(Confirmation::Pending);
        startSeriesRollback(nowMs);
        return;
    }
    if (seriesSession_.state() == SeriesSessionState::Prepared) {
        if (!seriesSession_.cancel(operation_.sessionId, nowMs)) {
            operation_.result = Result::Busy;
            return;
        }
    } else if (seriesSession_.state() == SeriesSessionState::Running
               || seriesSession_.state() == SeriesSessionState::Scheduled) {
        if (!seriesSession_.stop(operation_.sessionId, nowMs)) {
            operation_.result = Result::Busy;
            return;
        }
    } else if (seriesSession_.state() != SeriesSessionState::Finished
               && seriesSession_.state() != SeriesSessionState::Idle) {
        operation_.result = Result::Busy;
        return;
    }

    seriesPreparedConfirmed_ = false;
    output_ = Output::Waiting;
    identifying_ = false;
    selectGroupTargets(Confirmation::Confirmed);
    startOperation(nowMs);
}

bool VoyantController::seriesRecoveryAvailable(uint32_t nowMs) const {
    if (role() != Role::Leader || operation_.running
        || (seriesSession_.sessionId() == 0 && uncertainSessionId_ == 0)) return false;
    bool needed = seriesUncertain_;
    for (const auto& member : roster_.members) {
        if (!member.used) continue;
        const auto* peer = recoveryPeer(member, nowMs);
        if (!peer) return false;
        if (peer->boot != member.boot || !member.paired || peer->role == Role::Free) needed = true;
    }
    return needed;
}

void VoyantController::recoverSeries(uint32_t requestId, uint32_t nowMs) {
    const bool available = seriesRecoveryAvailable(nowMs);
    initOperation(Action::SeriesRecover, requestId);
    operation_.sessionId = seriesSession_.sessionId() ? seriesSession_.sessionId() : uncertainSessionId_;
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
    clearPendingSeriesStops(0);
    output_ = Output::Waiting;
    identifying_ = false;
    auto& local = operation_.targets[operation_.count++];
    local.mac = self_;
    local.boot = boot_;
    local.confirmation = Confirmation::Confirmed;
    for (auto& member : roster_.members) {
        if (!member.used) continue;
        const auto* peer = recoveryPeer(member, nowMs);
        auto& target = operation_.targets[operation_.count++];
        target.mac = member.mac;
        target.boot = peer->boot;
        target.recoveryPairRequired = member.boot != peer->boot || !member.paired
            || peer->role == Role::Free;
        if (target.recoveryPairRequired) {
            member.boot = peer->boot;
            member.paired = false;
            operation_.recoveryPairing = true;
        }
        member.clockSync = ClockExchange{};
    }
    startOperation(nowMs);
}

bool VoyantController::synchronizeClocks(uint32_t nowMs, ClockPoll poll) {
    return !seriesUncertain_ && sendClockProbes(nowMs, poll, operation_.blocksClock());
}

void VoyantController::startOperation(uint32_t nowMs) {
    sendRound(nowMs);
    finishOperation(nowMs);
}

void VoyantController::sendRound(uint32_t nowMs) {
    using Phase = network::GroupPhase;
    operation_.startRound(nowMs, operation_.scheduled ? Phase::Scheduled
        : operation_.action == Action::SeriesPrepare ? Phase::Prepare : Phase::Command);
    sendOperation();
}

void VoyantController::sendOperation() {
    for (size_t i = 0; i < operation_.count; ++i) {
        const auto& target = operation_.targets[i];
        if (!target.pending(operation_.rollingBack)) continue;
        VoyantMessage message;
        message.type = operation_.rollingBack
            ? operation_.scheduled ? MessageType::SeriesAbort : MessageType::SeriesCancel
            : operation_.action == Action::SeriesStop && !operation_.scheduled
                ? MessageType::SeriesAbort : messageType(operation_.action);
        if (operation_.action == Action::SeriesRecover) {
            message.type = operation_.recoveryPairing && target.recoveryPairRequired
                ? MessageType::Pair : MessageType::SeriesAbort;
        }
        if (operation_.action == Action::SeriesPrepare || operation_.action == Action::SeriesCancel
            || operation_.action == Action::SeriesStart
            || operation_.action == Action::SeriesSkipReload
            || operation_.action == Action::SeriesStop
            || (operation_.action == Action::SeriesRecover && message.type == MessageType::SeriesAbort)) {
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
        sendRequest(target.mac, target.boot, operation_.group, operation_.sequence, message);
    }
}

void VoyantController::applyMembershipAck(const CommandTarget& target) {
    const bool recovery = operation_.action == Action::SeriesRecover
        && operation_.recoveryPairing && target.recoveryPairRequired;
    if (operation_.action == Action::Pair || recovery) {
        membershipAck(target.mac, target.boot, true, target.result, recovery);
    } else if (operation_.action == Action::Unpair || operation_.action == Action::Dissolve) {
        membershipAck(target.mac, target.boot, false, target.result);
    }
}

void VoyantController::finishOperation(uint32_t nowMs) {
    if (operation_.action == Action::SeriesRecover) {
        finishSeriesRecovery(nowMs);
        return;
    }
    if (operation_.rollingBack) {
        if (operation_.pending()) return;
        const bool complete = operation_.confirmed(true);
        operation_.running = false;
        operation_.rollingBack = false;
        operation_.rollbackComplete = complete;
        if (!complete) {
            seriesUncertain_ = true;
            uncertainSessionId_ = operation_.sessionId;
            if (operation_.scheduled) {
                seriesStopUncertain_ = true;
                clearPendingSeriesStops(operation_.sessionId);
                for (size_t i = 1; i < operation_.count; ++i) {
                    const auto& target = operation_.targets[i];
                    if (target.rollbackConfirmation != Confirmation::Unconfirmed) continue;
                    auto& pending = pendingSeriesStops_[i - 1];
                    pending.mac = target.mac;
                    pending.boot = target.boot;
                    pending.group = operation_.group;
                    pending.sessionId = operation_.sessionId;
                    pending.sequence = operation_.sequence;
                    pending.lastSendMs = nowMs;
                    pending.used = true;
                    pending.rollback = true;
                }
            }
        } else {
            seriesUncertain_ = false;
            seriesStopUncertain_ = false;
            uncertainSessionId_ = 0;
        }
        return;
    }

    if (operation_.scheduled) {
        for (size_t i = 0; i < operation_.count; ++i) {
            if (operation_.targets[i].confirmation == Confirmation::Rejected
                || operation_.targets[i].confirmation == Confirmation::Unconfirmed) {
                operation_.result = operation_.targets[i].result;
                startSeriesRollback(nowMs);
                return;
            }
        }
    }
    if (operation_.pending()) return;
    if (operation_.scheduled && !Deadline{operation_.startAtMs}.reached(nowMs)) return;
    if (operation_.action == Action::SeriesSkipReload) {
        operation_.running = false;
        for (size_t i = 0; i < operation_.count; ++i) {
            const auto& target = operation_.targets[i];
            if (target.confirmation != Confirmation::Confirmed) {
                operation_.result = target.result;
                seriesUncertain_ = true;
                uncertainSessionId_ = operation_.sessionId;
                break;
            }
        }
        return;
    }
    if (operation_.action == Action::SeriesStop) {
        operation_.running = false;
        clearPendingSeriesStops(operation_.sessionId);
        bool confirmed = true;
        for (size_t i = 0; i < operation_.count; ++i) {
            auto& target = operation_.targets[i];
            if (target.confirmation == Confirmation::Confirmed) continue;
            confirmed = false;
            operation_.result = target.result;
            if (target.confirmation != Confirmation::Unconfirmed || i == 0) continue;
            for (auto& pending : pendingSeriesStops_) {
                if (!pending.used) {
                    pending.mac = target.mac;
                    pending.boot = target.boot;
                    pending.group = operation_.group;
                    pending.sessionId = operation_.sessionId;
                    pending.sequence = operation_.sequence;
                    pending.lastSendMs = nowMs;
                    pending.used = true;
                    break;
                }
            }
        }
        seriesStopUncertain_ = !confirmed;
        seriesUncertain_ = !confirmed;
        if (confirmed) uncertainSessionId_ = 0;
        else uncertainSessionId_ = operation_.sessionId;
        return;
    }
    if (operation_.action == Action::SeriesPrepare || operation_.action == Action::SeriesStart) {
        for (size_t i = 0; i < operation_.count; ++i) {
            const auto& target = operation_.targets[i];
            if (target.confirmation != Confirmation::Confirmed) {
                operation_.result = target.result;
                startSeriesRollback(nowMs);
                return;
            }
        }
    }

    operation_.running = false;
    if (operation_.action == Action::SeriesPrepare) {
        seriesPreparedConfirmed_ = true;
    }
    for (size_t i = 0; i < operation_.count; ++i) {
        if (operation_.targets[i].confirmation != Confirmation::Confirmed) {
            operation_.result = operation_.targets[i].result;
        }
    }
    if (operation_.action == Action::Dissolve && leaveGroup()) {
        onGroupLeft(nowMs);
    }
}

void VoyantController::finishSeriesRecovery(uint32_t nowMs) {
    if (operation_.pending()) return;
    for (size_t i = 0; i < operation_.count; ++i) {
        const auto& target = operation_.targets[i];
        if (target.confirmation != Confirmation::Confirmed) {
            operation_.result = target.result;
            operation_.running = false;
            return;
        }
        if (i == 0) continue;
        const auto* peer = roster_.findPeer(target.mac);
        if (!peer || peer->boot != target.boot || !peer->compatible
            || nowMs - peer->lastSeenMs >= peerExpiryMs) {
            operation_.result = Result::Unavailable;
            operation_.running = false;
            return;
        }
    }
    if (operation_.recoveryPairing) {
        operation_.recoveryPairing = false;
        // Pair ACKs must never count as stop ACKs, including delayed duplicates.
        operation_.sequence = nextSequence();
        for (size_t i = 1; i < operation_.count; ++i) {
            operation_.targets[i].confirmation = Confirmation::Pending;
        }
        sendRound(nowMs);
        return;
    }
    operation_.running = false;
    seriesUncertain_ = false;
    seriesStopUncertain_ = false;
    uncertainSessionId_ = 0;
}

void VoyantController::startSeriesRollback(uint32_t nowMs) {
    seriesPreparedConfirmed_ = false;
    uncertainSessionId_ = operation_.sessionId;
    operation_.rollbackAttempted = true;
    operation_.rollingBack = true;
    operation_.rollbackComplete = false;
    operation_.sequence = nextSequence();
    for (size_t i = 0; i < operation_.count; ++i) {
        auto& target = operation_.targets[i];
        target.rollbackRequired = false;
        target.rollbackConfirmation = Confirmation::Pending;
        target.rollbackResult = Result::Ok;
        if (i == 0) {
            target.rollbackRequired = true;
            if (operation_.scheduled ? abortSeries(operation_.sessionId, nowMs)
                                     : seriesSession_.cancel(operation_.sessionId, nowMs)) {
                target.rollbackConfirmation = Confirmation::Confirmed;
            } else {
                target.rollbackConfirmation = Confirmation::Unconfirmed;
                target.rollbackResult = Result::Busy;
            }
        } else if (operation_.scheduled || operation_.action == Action::SeriesStart
                   || target.confirmation != Confirmation::Rejected) {
            target.rollbackRequired = true;
        } else {
            target.rollbackConfirmation = Confirmation::Confirmed;
        }
    }
    startOperation(nowMs);
}

bool VoyantController::abortSeries(uint32_t sessionId, uint32_t nowMs) {
    if (seriesSession_.state() == SeriesSessionState::Idle) return true;
    if (seriesSession_.sessionId() != sessionId) return false;
    // Une série terminée n'est pas ramenée à l'attente par une récupération : elle reste en rouge.
    const bool stopped = (seriesSession_.state() != SeriesSessionState::Finished
                          && seriesSession_.cancel(sessionId, nowMs))
        || seriesSession_.stop(sessionId, nowMs);
    if (stopped) {
        output_ = Output::Waiting;
        identifying_ = false;
    }
    return stopped;
}

void VoyantController::clearPendingSeriesStops(uint32_t sessionId) {
    for (auto& pending : pendingSeriesStops_) {
        if (pending.used && (sessionId == 0 || pending.sessionId == sessionId)) {
            pending = PendingSeriesStop{};
        }
    }
}

void VoyantController::retryPendingSeriesStops(uint32_t nowMs) {
    if (!seriesStopUncertain_) return;
    for (auto& pending : pendingSeriesStops_) {
        if (!pending.used || nowMs - pending.lastSendMs < Timing::recoveryRetryMs) continue;
        const auto* member = roster_.findMember(pending.mac);
        if (!member || !member->paired || member->boot != pending.boot
            || !memberReachable(*member, nowMs)) continue;

        VoyantMessage message;
        message.type = MessageType::SeriesAbort;
        message.sessionId = pending.sessionId;
        sendRequest(pending.mac, pending.boot, pending.group, pending.sequence, message);
        pending.lastSendMs = nowMs;
    }
}

void VoyantController::resolvePendingSeriesStop(const MacAddress& source,
                                              const VoyantMessage& message, Result result) {
    for (auto& pending : pendingSeriesStops_) {
        if (!pending.used || pending.mac != source || pending.boot != message.boot
            || pending.group != message.group || pending.sequence != message.sequence) continue;

        const uint32_t sessionId = pending.sessionId;
        const bool rollback = pending.rollback;
        pending = PendingSeriesStop{};
        if ((!rollback && operation_.action != Action::SeriesStop) || operation_.sequence != message.sequence
            || operation_.sessionId != sessionId) return;

        auto* target = operation_.findTarget(source, message.boot);
        if (!target) return;
        target->settle(rollback, result);
        if (result != Result::Ok || !operation_.confirmed(rollback)) return;
        if (rollback) operation_.rollbackComplete = true;
        else operation_.result = Result::Ok;
        seriesStopUncertain_ = false;
        seriesUncertain_ = false;
        uncertainSessionId_ = 0;
        return;
    }
}

Result VoyantController::applyRequest(const VoyantMessage& message, uint32_t nowMs, bool ownLeader) {
    if (!batteryReady(battery_) && message.type != MessageType::SeriesCancel
        && message.type != MessageType::SeriesStop && message.type != MessageType::SeriesAbort
        && message.type != MessageType::Release && message.type != MessageType::GreenOff) {
        return Result::Unavailable;
    }
    if (message.type != MessageType::SeriesPrepare
        && message.type != MessageType::SeriesStart
        && message.type != MessageType::SeriesCancel
        && message.type != MessageType::SeriesSkipReload
        && message.type != MessageType::SeriesStop
        && message.type != MessageType::SeriesAbort
        && message.type != MessageType::ClockRequest) {
        if (ownLeader && seriesSession_.state() == SeriesSessionState::Finished)
            seriesSession_.reset(seriesSession_.sessionId(), nowMs);
        if (seriesSession_.state() != SeriesSessionState::Idle) return Result::Busy;
    }
    if (message.type == MessageType::Pair || message.type == MessageType::ClockRequest) return Result::Ok;
    if (message.type == MessageType::Identify) {
        identifying_ = true;
        identifyStartedMs_ = nowMs;
        return Result::Ok;
    }
    if (message.type == MessageType::SeriesPrepare) {
        SeriesEngine validator;
        if (!validator.configure(message.seriesConfig)) {
            return Result::Invalid;
        }
        if (!seriesSession_.prepare(message.sessionId, message.seriesConfig)) {
            return Result::Busy;
        }
        groupRedPercent_ = message.redPercent;
        groupGreenPercent_ = message.greenPercent;
        groupBrightnessKnown_ = true;
        output_ = Output::Waiting;
        identifying_ = false;
        return Result::Ok;
    }
    if (message.type == MessageType::SeriesCancel) {
        return seriesSession_.cancel(message.sessionId, nowMs) ? Result::Ok : Result::Busy;
    }
    if (message.type == MessageType::SeriesStart) {
        if (!Deadline{message.startAtMs}.hasLead(nowMs, seriesStartMinLeadMs)) {
            return Result::Invalid;
        }
        if (!seriesSession_.schedule(message.sessionId, nowMs, message.startAtMs)) {
            return Result::Busy;
        }
        output_ = Output::Waiting;
        identifying_ = false;
        return Result::Ok;
    }
    if (message.type == MessageType::SeriesSkipReload) {
        if (!Deadline{message.startAtMs}.hasLead(nowMs, seriesStartMinLeadMs)) return Result::Invalid;
        if (!seriesSession_.scheduleSkipReload(message.sessionId, nowMs, message.startAtMs)) {
            return Result::Busy;
        }
        return Result::Ok;
    }
    if (message.type == MessageType::SeriesStop) {
        if (!Deadline{message.startAtMs}.hasLead(nowMs, seriesStartMinLeadMs)) return Result::Invalid;
        if (!seriesSession_.scheduleStop(message.sessionId, nowMs, message.startAtMs)) return Result::Busy;
        return Result::Ok;
    }
    if (message.type == MessageType::SeriesAbort) {
        if (!abortSeries(message.sessionId, nowMs)) return Result::Busy;
        return Result::Ok;
    }
    if (message.type == MessageType::Release) return Result::Ok;
    if (message.type == MessageType::GreenOn || message.type == MessageType::GreenOff) {
        output_ = message.type == MessageType::GreenOn ? Output::Green : Output::Off;
        identifying_ = false;
    } else {
        return Result::Invalid;
    }
    return Result::Ok;
}

void VoyantController::onAcknowledgement(const MacAddress& source, const VoyantMessage& message,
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

bool VoyantController::ledOverride(uint32_t nowMs, uint8_t& red, uint8_t& green) const {
    if (identifying_ && nowMs - identifyStartedMs_ < 2000) {
        red = 0;
        green = (nowMs - identifyStartedMs_) % 500 < 250 ? 255 : 0;
        return true;
    }
    if (output_ == Output::Waiting) {
        return false;
    }
    red = 0;
    green = output_ == Output::Green ? 255 : 0;
    return true;
}

void VoyantController::setBrightness(uint8_t redPercent, uint8_t greenPercent) {
    ownRedPercent_ = redPercent;
    ownGreenPercent_ = greenPercent;
}

void VoyantController::ledBrightness(uint8_t& redPercent, uint8_t& greenPercent) const {
    const bool followed = role() == Role::Follower && groupBrightnessKnown_;
    redPercent = followed ? groupRedPercent_ : ownRedPercent_;
    greenPercent = followed ? groupGreenPercent_ : ownGreenPercent_;
}

} // namespace prestatir
