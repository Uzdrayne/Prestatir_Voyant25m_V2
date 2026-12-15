#include "GroupController.h"

#include <string.h>

namespace prestatir {
namespace {
// Réassemble le nom d'un voyant à partir des morceaux diffusés dans ses annonces.
void applyNameChunk(GroupPeer& peer, NameAssembly& assembly, const GroupMessage& message) {
    if (message.protocolVersion != groupProtocolVersion) return;
    if (message.nameCount == 0) {
        memset(peer.name, 0, sizeof(peer.name));
        assembly.count = 0;
        assembly.mask = 0;
        return;
    }
    if (message.nameCount != assembly.count || message.nameChecksum != assembly.checksum) {
        assembly.count = message.nameCount;
        assembly.checksum = message.nameChecksum;
        assembly.mask = 0;
        memset(assembly.buffer, 0, sizeof(assembly.buffer));
    }
    memcpy(assembly.buffer + static_cast<size_t>(message.nameIndex) * nameChunkBytes,
           message.nameData, nameChunkBytes);
    assembly.mask = static_cast<uint8_t>(assembly.mask | (1u << message.nameIndex));
    if (assembly.mask == static_cast<uint8_t>((1u << assembly.count) - 1)) {
        if (deviceNameChecksum(assembly.buffer) == assembly.checksum && validDeviceName(assembly.buffer)) {
            memcpy(peer.name, assembly.buffer, sizeof(peer.name));
        }
        assembly.mask = 0;
    }
}

constexpr uint32_t retryMs = 300;
constexpr uint32_t commandTimeoutMs = 3000;
constexpr uint32_t stopRetryMs = 1000;
constexpr uint32_t clockExchangeTimeoutMs = 1000;
constexpr uint32_t clockSyncMinIntervalMs = 100;
const MacAddress broadcast{0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

uint32_t operationTimeoutMs(const GroupOperation& operation) {
    if (operation.scheduled && !operation.rollingBack) {
        return GroupController::seriesActionTimeoutMs;
    }
    if (!operation.rollingBack && operation.action == Action::SeriesPrepare) {
        return GroupController::seriesPrepareTimeoutMs;
    }
    return commandTimeoutMs;
}

bool confirmationsPending(const GroupOperation& operation) {
    for (size_t i = 0; i < operation.count; ++i) {
        if (operation.targets[i].confirmation == Confirmation::Pending) return true;
    }
    return false;
}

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

void GroupController::begin(const MacAddress& self, uint32_t boot, GroupTransport& transport) {
    self_ = self;
    boot_ = boot;
    transport_ = &transport;
}

uint32_t GroupController::nextSequence() {
    if (++sequence_ == 0) {
        ++sequence_;
    }
    return sequence_;
}

bool GroupController::memberPowerReady(const GroupMember& member) const {
    for (const auto& peer : peers_) {
        if (peer.active && peer.mac == member.mac && peer.boot == member.boot) {
            return batteryReady(peer.battery);
        }
    }
    return false;
}

void GroupController::setBatteryStatus(const BatteryStatus& status, uint32_t nowMs) {
    if (status.state != battery_.state) lastAnnouncementMs_ = nowMs - 1000;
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

GroupPeer* GroupController::findPeer(const MacAddress& mac) {
    for (auto& peer : peers_) {
        if (peer.active && peer.mac == mac) {
            return &peer;
        }
    }
    return nullptr;
}

GroupMember* GroupController::findMember(const MacAddress& mac) {
    for (auto& member : members_) {
        if (member.used && member.mac == mac) {
            return &member;
        }
    }
    return nullptr;
}

GroupPeer* GroupController::observe(const MacAddress& mac, uint32_t nowMs) {
    auto* peer = findPeer(mac);
    if (!peer) {
        for (auto& candidate : peers_) {
            if (!candidate.active) {
                peer = &candidate;
                *peer = GroupPeer{};
                nameAssembly_[peer - peers_] = NameAssembly{};
                peer->mac = mac;
                peer->active = true;
                break;
            }
        }
    }
    if (peer) {
        peer->lastSeenMs = nowMs;
    }
    return peer;
}

void GroupController::observeLegacy(const MacAddress& source, uint32_t nowMs) {
    if (source != self_) {
        auto* peer = observe(source, nowMs);
        if (peer) {
            peer->boot = 0;
            peer->group = 0;
            peer->owner = MacAddress{};
            peer->role = Role::Free;
        }
    }
}

bool GroupController::transmit(const MacAddress& target, GroupMessage message) {
    message.boot = boot_;
    return transport_->send(target, message);
}

void GroupController::resetMembership(uint32_t nowMs) {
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
    role_ = Role::Free;
    owner_ = MacAddress{};
    leaderBoot_ = 0;
    group_ = 0;
    output_ = Output::Waiting;
    identifying_ = false;
    groupBrightnessKnown_ = false;
    seriesPreparedConfirmed_ = false;
    seriesUncertain_ = false;
    seriesStopUncertain_ = false;
    uncertainSessionId_ = 0;
    for (auto& pending : pendingSeriesStops_) pending = PendingSeriesStop{};
}

void GroupController::update(uint32_t nowMs) {
    for (auto& member : members_) {
        if (member.clockSequence != 0
            && nowMs - member.clockSentMs >= clockExchangeTimeoutMs) {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
            ++probes_.timeouts;
#endif
            member.clockSequence = 0;
        }
    }
    if (identifying_ && nowMs - identifyStartedMs_ >= 2000) {
        identifying_ = false;
    }
    if (role_ == Role::Follower && nowMs - lastLeaderMs_ >= leaseMs
        && seriesSession_.state() != SeriesSessionState::Scheduled
        && seriesSession_.state() != SeriesSessionState::Running) {
        resetMembership(nowMs);
    }
    for (auto& peer : peers_) {
        if (peer.active && nowMs - peer.lastSeenMs >= peerExpiryMs) {
            peer.active = false;
        }
    }
    if (nowMs - lastAnnouncementMs_ >= 1000) {
        lastAnnouncementMs_ = nowMs;
        GroupMessage message;
        message.type = MessageType::Announcement;
        message.value = static_cast<uint8_t>(role_);
        message.group = group_;
        message.owner = owner_;
        message.battery = battery_;
        if (nameChunkCount_ > 0) {
            const size_t length = strlen(name_);
            const uint8_t index = nextNameChunk_ % nameChunkCount_;
            message.nameCount = nameChunkCount_;
            message.nameIndex = index;
            message.nameChecksum = deviceNameChecksum(name_);
            const size_t offset = static_cast<size_t>(index) * nameChunkBytes;
            memcpy(message.nameData, name_ + offset, length - offset < nameChunkBytes ? length - offset : nameChunkBytes);
            nextNameChunk_ = static_cast<uint8_t>((index + 1) % nameChunkCount_);
        }
        transmit(broadcast, message);
    }
    if (operation_.running) {
        const bool waiting = operation_.rollingBack || confirmationsPending(operation_);
        if (waiting && nowMs - operation_.startedMs >= operationTimeoutMs(operation_)) {
            if (operation_.rollingBack) {
                for (size_t i = 0; i < operation_.count; ++i) {
                    auto& target = operation_.targets[i];
                    if (target.rollbackRequired
                        && target.rollbackConfirmation == Confirmation::Pending) {
                        target.rollbackConfirmation = Confirmation::Unconfirmed;
                        target.rollbackResult = Result::Timeout;
                    }
                }
            } else {
                for (size_t i = 0; i < operation_.count; ++i) {
                    auto& target = operation_.targets[i];
                    if (target.confirmation == Confirmation::Pending) {
                        target.confirmation = Confirmation::Unconfirmed;
                        target.result = Result::Timeout;
                    }
                }
            }
            finishOperation(nowMs);
        } else if (waiting && (!operation_.scheduled || operation_.rollingBack || !operation_.retried)
                   && nowMs - operation_.lastSendMs >= (operation_.scheduled && !operation_.rollingBack
                       ? seriesActionRetryMs : retryMs)) {
            operation_.retried = true;
            sendOperation(nowMs);
        }
        if (operation_.running) finishOperation(nowMs);
    }
    seriesSession_.update(nowMs);
    if (!operation_.running) retryPendingSeriesStops(nowMs);
}

bool GroupController::canForgetPeer(const MacAddress& mac) const {
    if (mac == broadcast || mac == owner_) return false;
    for (const auto& peer : peers_) {
        if (peer.active && peer.mac == mac) return false;
    }
    for (const auto& member : members_) {
        if (member.used && member.mac == mac) return false;
    }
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

bool GroupController::memberReachable(const GroupMember& member, uint32_t nowMs) const {
    for (const auto& peer : peers_) {
        if (peer.active && peer.mac == member.mac && peer.boot == member.boot
            && peer.compatible
            && nowMs - peer.lastSeenMs < peerExpiryMs
            && peer.role == Role::Follower && peer.group == group_ && peer.owner == self_) {
            return member.paired;
        }
    }
    return false;
}

void GroupController::execute(Action action, const MacAddress& target, uint32_t requestId, uint32_t nowMs) {
    // The application admits one web command until its report is complete.
    operation_ = GroupOperation{};
    operation_.requestId = requestId;
    operation_.action = action;
    operation_.sequence = nextSequence();
    operation_.group = group_;
    operation_.startedMs = nowMs;
    if (seriesUncertain_ || (!batteryReady(battery_) && action != Action::Unpair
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
    if (role_ == Role::Follower) {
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
        if (role_ != Role::Free) {
            operation_.result = Result::Busy;
            return;
        }
        role_ = Role::Leader;
        owner_ = self_;
        group_ = operation_.sequence;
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
            auto* peer = findPeer(target);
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
        if (role_ != Role::Leader) {
            operation_.result = Result::NotMember;
            return;
        }
        if (action == Action::Pair || action == Action::Unpair) {
            auto* member = findMember(target);
            if (action == Action::Pair) {
                auto* peer = findPeer(target);
                if (!peer || !peer->boot || !peer->compatible || target == self_
                    || nowMs - peer->lastSeenMs >= peerExpiryMs) {
                    operation_.result = Result::Unavailable;
                    return;
                }
                if (!member) {
                    for (auto& candidate : members_) {
                        if (!candidate.used) {
                            member = &candidate;
                            *member = GroupMember{};
                            member->used = true;
                            member->mac = target;
                            member->boot = peer->boot;
                            break;
                        }
                    }
                }
                if (!member) {
                    operation_.result = Result::Full;
                    return;
                }
                if (member->boot != peer->boot) {
                    operation_.result = Result::Unavailable;
                    return;
                }
            }
            if (!member) {
                operation_.result = Result::NotMember;
                return;
            }
            auto* peer = findPeer(target);
            if (action == Action::Unpair && peer && peer->boot && peer->boot != member->boot) {
                *member = GroupMember{};
                return;
            }
            operation_.targets[0].mac = member->mac;
            operation_.targets[0].boot = member->boot;
            operation_.count = 1;
        } else {
            if (action == Action::GreenOn) {
                for (const auto& member : members_) {
                    if (member.used && !memberReachable(member, nowMs)) {
                        operation_.result = Result::Unavailable;
                        return;
                    }
                }
            }
            output_ = action == Action::GreenOn ? Output::Green : Output::Off;
            identifying_ = false;
            auto& local = operation_.targets[operation_.count++];
            local.mac = self_;
            local.boot = boot_;
            local.confirmation = Confirmation::Confirmed;
            for (const auto& member : members_) {
                if (member.used) {
                    auto& destination = operation_.targets[operation_.count++];
                    destination.mac = member.mac;
                    destination.boot = member.boot;
                }
            }
        }
    }
    operation_.running = true;
    sendOperation(nowMs);
    finishOperation(nowMs);
}

bool GroupController::qualifyMember(const GroupMember& member, uint32_t nowMs, ClockQuality& quality) {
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
    else if (!member.clockSync.quality(nowMs, clockReadinessMaxAgeMs, clockReadinessMaxRoundTripMs,
                                       clockReadinessMaxUncertaintyMs, quality, diagnostics)) {
        reason = diagnostics && diagnostics->usable >= 3 ? "uncertainty" : "samples";
    }
    if (!reason) return true;
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    operation_.refusedMember = member.mac;
    operation_.refusal = reason;
    operation_.clockDiagnostics = sampleStats;
#endif
    return false;
}

void GroupController::prepareSeries(uint32_t sessionId, const SeriesConfig& config,
                                    uint32_t requestId, uint32_t nowMs) {
    operation_ = GroupOperation{};
    operation_.requestId = requestId;
    operation_.action = Action::SeriesPrepare;
    operation_.sequence = nextSequence();
    operation_.group = group_;
    operation_.sessionId = sessionId;
    operation_.seriesConfig = config;
    operation_.startedMs = nowMs;

    if (seriesUncertain_ || !batteryReady(battery_)) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (role_ != Role::Leader || sessionId == 0) {
        operation_.result = role_ == Role::Leader ? Result::Invalid : Result::NotMember;
        return;
    }
    for (const auto& member : members_) {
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

    auto& local = operation_.targets[operation_.count++];
    local.mac = self_;
    local.boot = boot_;
    local.confirmation = Confirmation::Confirmed;
    for (const auto& member : members_) {
        if (member.used) {
            auto& target = operation_.targets[operation_.count++];
            target.mac = member.mac;
            target.boot = member.boot;
        }
    }
    operation_.running = true;
    sendOperation(nowMs);
    finishOperation(nowMs);
}

void GroupController::startSeries(uint32_t requestId, uint32_t nowMs) {
    operation_ = GroupOperation{};
    operation_.requestId = requestId;
    operation_.action = Action::SeriesStart;
    operation_.sequence = nextSequence();
    operation_.group = group_;
    operation_.sessionId = seriesSession_.sessionId();
    operation_.startedMs = nowMs;

    if (seriesUncertain_ || !batteryReady(battery_)) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (role_ != Role::Leader) {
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

bool GroupController::scheduleSeriesAction(uint32_t nowMs) {
    if (operation_.action != Action::SeriesStop && !batteryReady(battery_)) {
        operation_.result = Result::Unavailable;
        return false;
    }
    operation_.startAtMs = nowMs + seriesStartLeadMs;
    ClockQuality qualities[maxMembers - 1]{};
    for (size_t i = 0; i < maxMembers - 1; ++i) {
        const auto& member = members_[i];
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
    auto& local = operation_.targets[operation_.count++];
    local.mac = self_;
    local.boot = boot_;
    local.startAtMs = operation_.startAtMs;
    local.confirmation = Confirmation::Confirmed;
    for (size_t i = 0; i < maxMembers - 1; ++i) {
        const auto& member = members_[i];
        if (member.used) {
            auto& target = operation_.targets[operation_.count++];
            target.mac = member.mac;
            target.boot = member.boot;
            target.startAtMs = peerTime(operation_.startAtMs, qualities[i].offsetMs);
        }
    }
    operation_.running = true;
    sendOperation(nowMs);
    finishOperation(nowMs);
    return true;
}

void GroupController::cancelSeries(uint32_t sessionId, uint32_t requestId, uint32_t nowMs) {
    operation_ = GroupOperation{};
    operation_.requestId = requestId;
    operation_.action = Action::SeriesCancel;
    operation_.sequence = nextSequence();
    operation_.group = group_;
    operation_.sessionId = sessionId;
    operation_.startedMs = nowMs;

    if (seriesUncertain_) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (role_ != Role::Leader || sessionId == 0) {
        operation_.result = role_ == Role::Leader ? Result::Invalid : Result::NotMember;
        return;
    }
    if (!seriesSession_.cancel(sessionId, nowMs)) {
        operation_.result = Result::Busy;
        return;
    }
    seriesPreparedConfirmed_ = false;
    uncertainSessionId_ = 0;

    auto& local = operation_.targets[operation_.count++];
    local.mac = self_;
    local.boot = boot_;
    local.confirmation = Confirmation::Confirmed;
    for (const auto& member : members_) {
        if (member.used) {
            auto& target = operation_.targets[operation_.count++];
            target.mac = member.mac;
            target.boot = member.boot;
        }
    }
    operation_.running = true;
    sendOperation(nowMs);
    finishOperation(nowMs);
}

void GroupController::skipSeriesReload(uint32_t requestId, uint32_t nowMs) {
    operation_ = GroupOperation{};
    operation_.requestId = requestId;
    operation_.action = Action::SeriesSkipReload;
    operation_.sequence = nextSequence();
    operation_.group = group_;
    operation_.sessionId = seriesSession_.sessionId();
    operation_.startedMs = nowMs;

    if (seriesUncertain_) {
        operation_.result = Result::Unavailable;
        return;
    }
    if (role_ != Role::Leader) {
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

void GroupController::stopSeries(uint32_t requestId, uint32_t nowMs) {
    operation_ = GroupOperation{};
    operation_.requestId = requestId;
    operation_.action = Action::SeriesStop;
    operation_.sequence = nextSequence();
    operation_.group = group_;
    operation_.sessionId = seriesSession_.sessionId();
    if (operation_.sessionId == 0) operation_.sessionId = uncertainSessionId_;
    operation_.startedMs = nowMs;

    if (role_ != Role::Leader) {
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
        operation_.count = 0;
        auto& local = operation_.targets[operation_.count++];
        local.mac = self_;
        local.boot = boot_;
        for (const auto& member : members_) {
            if (!member.used) continue;
            auto& target = operation_.targets[operation_.count++];
            target.mac = member.mac;
            target.boot = member.boot;
        }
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
    auto& local = operation_.targets[operation_.count++];
    local.mac = self_;
    local.boot = boot_;
    local.confirmation = Confirmation::Confirmed;
    for (const auto& member : members_) {
        if (member.used) {
            auto& target = operation_.targets[operation_.count++];
            target.mac = member.mac;
            target.boot = member.boot;
        }
    }
    operation_.running = true;
    sendOperation(nowMs);
    finishOperation(nowMs);
}

const GroupPeer* GroupController::recoveryPeer(const GroupMember& member, uint32_t nowMs) const {
    for (const auto& peer : peers_) {
        if (!peer.active || peer.mac != member.mac || !peer.boot || !peer.compatible
            || nowMs - peer.lastSeenMs >= peerExpiryMs) continue;
        if ((peer.role == Role::Free && peer.group == 0 && peer.owner == MacAddress{})
            || (peer.role == Role::Follower && peer.group == group_ && peer.owner == self_)) {
            return &peer;
        }
    }
    return nullptr;
}

bool GroupController::seriesRecoveryAvailable(uint32_t nowMs) const {
    if (role_ != Role::Leader || operation_.running
        || (seriesSession_.sessionId() == 0 && uncertainSessionId_ == 0)) return false;
    bool needed = seriesUncertain_;
    for (const auto& member : members_) {
        if (!member.used) continue;
        const auto* peer = recoveryPeer(member, nowMs);
        if (!peer) return false;
        if (peer->boot != member.boot || !member.paired || peer->role == Role::Free) needed = true;
    }
    return needed;
}

void GroupController::recoverSeries(uint32_t requestId, uint32_t nowMs) {
    const bool available = seriesRecoveryAvailable(nowMs);
    operation_ = GroupOperation{};
    operation_.requestId = requestId;
    operation_.action = Action::SeriesRecover;
    operation_.sequence = nextSequence();
    operation_.group = group_;
    operation_.sessionId = seriesSession_.sessionId() ? seriesSession_.sessionId() : uncertainSessionId_;
    operation_.startedMs = nowMs;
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
    for (auto& member : members_) {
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
        member.clockSync = ClockSyncEstimator{};
        member.clockSequence = 0;
        member.initialProbes = 0;
    }
    operation_.running = true;
    sendOperation(nowMs);
    finishOperation(nowMs);
}

bool GroupController::synchronizeClocks(uint32_t nowMs, ClockPoll poll) {
    if (role_ != Role::Leader || seriesUncertain_
        || (clockSyncStarted_ && nowMs - lastClockSyncMs_ < clockSyncMinIntervalMs)) {
        return false;
    }
    // A newer clock sequence must not invalidate an action still awaiting retry.
    bool blocked = operation_.running && (!operation_.scheduled || operation_.rollingBack);
    for (size_t i = 0; operation_.running && !blocked && i < operation_.count; ++i) {
        blocked = operation_.targets[i].confirmation != Confirmation::Confirmed;
    }
    size_t attempted = 0;
    bool allSent = true;
    for (auto& member : members_) {
        if (!member.used) {
            continue;
        }
        if (!member.paired || !memberReachable(member, nowMs)) {
            allSent = false;
            continue;
        }
        if (member.clockSequence != 0) {
            allSent = false;
            continue;
        }
        // Only actual attempts consume a slot; recheck a blocked probe after the command ACK.
        // Fill the five-sample window quickly, then leave slack before the 2 s age limit.
        const uint32_t interval = member.initialProbes < ClockSyncEstimator::sampleCapacity ? 150 : 450;
        if (poll == ClockPoll::Acquisition && member.initialProbes && nowMs - member.clockSentMs < interval) continue;
        if (blocked) {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
            ++probes_.blocked;
#endif
            return false;
        }

        GroupMessage request;
        request.type = MessageType::ClockSyncRequest;
        request.targetBoot = member.boot;
        request.group = group_;
        request.sequence = nextSequence();
        request.owner = self_;
        request.clockT1Ms = nowMs;
        member.clockSequence = request.sequence;
        member.clockSentMs = nowMs;
        if (member.initialProbes < ClockSyncEstimator::sampleCapacity) ++member.initialProbes;
        ++attempted;
        if (!transmit(member.mac, request)) {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
            ++probes_.sendFailures;
#endif
            member.clockSequence = 0;
            allSent = false;
        }
    }
    if (attempted > 0) {
        lastClockSyncMs_ = nowMs;
        clockSyncStarted_ = true;
    }
    return attempted > 0 && allSent;
}

bool GroupController::clockQuality(const MacAddress& mac, uint32_t nowMs,
                                  uint32_t maxAgeMs, uint32_t maxRoundTripMs,
                                  uint32_t maxUncertaintyMs, ClockQuality& result) const {
    for (const auto& member : members_) {
        if (member.used && member.mac == mac && member.paired
            && memberReachable(member, nowMs)) {
            return member.clockSync.quality(nowMs, maxAgeMs, maxRoundTripMs,
                                            maxUncertaintyMs, result);
        }
    }
    return false;
}

void GroupController::sendOperation(uint32_t nowMs) {
    operation_.lastSendMs = nowMs;
    for (size_t i = 0; i < operation_.count; ++i) {
        const auto& target = operation_.targets[i];
        if (operation_.rollingBack
            ? !target.rollbackRequired || target.rollbackConfirmation != Confirmation::Pending
            : target.confirmation != Confirmation::Pending) {
            continue;
        }
        GroupMessage message;
        message.type = operation_.rollingBack
            ? operation_.scheduled ? MessageType::SeriesAbort : MessageType::SeriesCancel
            : operation_.action == Action::SeriesStop && !operation_.scheduled
                ? MessageType::SeriesAbort : messageType(operation_.action);
        if (operation_.action == Action::SeriesRecover) {
            message.type = operation_.recoveryPairing && target.recoveryPairRequired
                ? MessageType::Pair : MessageType::SeriesAbort;
        }
        message.targetBoot = target.boot;
        message.group = operation_.group;
        message.sequence = operation_.sequence;
        message.owner = self_;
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
        transmit(target.mac, message);
    }
}

void GroupController::applyAck(size_t index, Result result) {
    auto& target = operation_.targets[index];
    if (operation_.rollingBack) {
        target.rollbackResult = result;
        target.rollbackConfirmation = result == Result::Ok
            ? Confirmation::Confirmed : Confirmation::Rejected;
        return;
    }
    target.result = result;
    target.confirmation = result == Result::Ok ? Confirmation::Confirmed : Confirmation::Rejected;
    auto* member = findMember(target.mac);
    if ((operation_.action == Action::Pair || (operation_.action == Action::SeriesRecover
        && operation_.recoveryPairing && target.recoveryPairRequired)) && member) {
        if (result == Result::Ok) {
            member->paired = true;
        } else if (!member->paired && operation_.action == Action::Pair) {
            *member = GroupMember{};
        }
    }
    if ((operation_.action == Action::Unpair || operation_.action == Action::Dissolve) && member
        && (result == Result::Ok || result == Result::NotMember)) {
        *member = GroupMember{};
    }
}

void GroupController::finishOperation(uint32_t nowMs) {
    if (operation_.action == Action::SeriesRecover) {
        finishSeriesRecovery(nowMs);
        return;
    }
    if (operation_.rollingBack) {
        bool complete = true;
        for (size_t i = 0; i < operation_.count; ++i) {
            const auto& target = operation_.targets[i];
            if (target.rollbackRequired) {
                if (target.rollbackConfirmation == Confirmation::Pending) return;
                if (target.rollbackConfirmation != Confirmation::Confirmed) complete = false;
            }
        }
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
    for (size_t i = 0; i < operation_.count; ++i) {
        if (operation_.targets[i].confirmation == Confirmation::Pending) return;
    }
    if (operation_.scheduled && nowMs - operation_.startAtMs > 0x7fffffffUL) return;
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
    if (operation_.action == Action::Dissolve) {
        for (const auto& member : members_) {
            if (member.used) {
                return;
            }
        }
        resetMembership(nowMs);
    }
}

void GroupController::finishSeriesRecovery(uint32_t nowMs) {
    for (size_t i = 0; i < operation_.count; ++i) {
        if (operation_.targets[i].confirmation == Confirmation::Pending) return;
    }
    for (size_t i = 0; i < operation_.count; ++i) {
        const auto& target = operation_.targets[i];
        if (target.confirmation != Confirmation::Confirmed) {
            operation_.result = target.result;
            operation_.running = false;
            return;
        }
        if (i == 0) continue;
        const auto* peer = findPeer(target.mac);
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
        operation_.startedMs = nowMs;
        for (size_t i = 1; i < operation_.count; ++i) {
            operation_.targets[i].confirmation = Confirmation::Pending;
        }
        sendOperation(nowMs);
        return;
    }
    operation_.running = false;
    seriesUncertain_ = false;
    seriesStopUncertain_ = false;
    uncertainSessionId_ = 0;
}

void GroupController::startSeriesRollback(uint32_t nowMs) {
    seriesPreparedConfirmed_ = false;
    uncertainSessionId_ = operation_.sessionId;
    operation_.rollbackAttempted = true;
    operation_.rollingBack = true;
    operation_.rollbackComplete = false;
    operation_.sequence = nextSequence();
    operation_.startedMs = nowMs;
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
    operation_.running = true;
    sendOperation(nowMs);
    finishOperation(nowMs);
}

bool GroupController::abortSeries(uint32_t sessionId, uint32_t nowMs) {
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

void GroupController::clearPendingSeriesStops(uint32_t sessionId) {
    for (auto& pending : pendingSeriesStops_) {
        if (pending.used && (sessionId == 0 || pending.sessionId == sessionId)) {
            pending = PendingSeriesStop{};
        }
    }
}

void GroupController::retryPendingSeriesStops(uint32_t nowMs) {
    if (!seriesStopUncertain_) return;
    for (auto& pending : pendingSeriesStops_) {
        if (!pending.used || nowMs - pending.lastSendMs < stopRetryMs) continue;
        const auto* member = findMember(pending.mac);
        if (!member || !member->paired || member->boot != pending.boot
            || !memberReachable(*member, nowMs)) continue;

        GroupMessage message;
        message.type = MessageType::SeriesAbort;
        message.targetBoot = pending.boot;
        message.group = pending.group;
        message.sequence = pending.sequence;
        message.owner = self_;
        message.sessionId = pending.sessionId;
        transmit(pending.mac, message);
        pending.lastSendMs = nowMs;
    }
}

void GroupController::resolvePendingSeriesStop(const MacAddress& source,
                                              const GroupMessage& message, Result result) {
    for (auto& pending : pendingSeriesStops_) {
        if (!pending.used || pending.mac != source || pending.boot != message.boot
            || pending.group != message.group || pending.sequence != message.sequence) continue;

        const uint32_t sessionId = pending.sessionId;
        const bool rollback = pending.rollback;
        pending = PendingSeriesStop{};
        if ((!rollback && operation_.action != Action::SeriesStop) || operation_.sequence != message.sequence
            || operation_.sessionId != sessionId) return;

        for (size_t i = 0; i < operation_.count; ++i) {
            auto& target = operation_.targets[i];
            if (target.mac != source || target.boot != message.boot) continue;
            if (rollback) {
                target.rollbackResult = result;
                target.rollbackConfirmation = result == Result::Ok
                    ? Confirmation::Confirmed : Confirmation::Rejected;
            } else {
                target.result = result;
                target.confirmation = result == Result::Ok
                    ? Confirmation::Confirmed : Confirmation::Rejected;
            }
            break;
        }

        if (result != Result::Ok) return;
        for (size_t i = 0; i < operation_.count; ++i) {
            if ((rollback ? operation_.targets[i].rollbackConfirmation
                          : operation_.targets[i].confirmation) != Confirmation::Confirmed) return;
        }
        if (rollback) operation_.rollbackComplete = true;
        else operation_.result = Result::Ok;
        seriesStopUncertain_ = false;
        seriesUncertain_ = false;
        uncertainSessionId_ = 0;
        return;
    }
}

Result GroupController::applyRequest(const MacAddress& source, const GroupMessage& message, uint32_t nowMs) {
    const bool ownLeader = role_ == Role::Follower && owner_ == source
        && leaderBoot_ == message.boot && group_ == message.group;
    if (message.protocolVersion != groupProtocolVersion) {
        return Result::Unavailable;
    }
    if (!batteryReady(battery_) && message.type != MessageType::SeriesCancel
        && message.type != MessageType::SeriesStop && message.type != MessageType::SeriesAbort
        && message.type != MessageType::Release && message.type != MessageType::GreenOff) {
        return Result::Unavailable;
    }
    if (ownLeader && seriesSession_.state() == SeriesSessionState::Finished
        && message.type != MessageType::SeriesPrepare
        && message.type != MessageType::SeriesStart
        && message.type != MessageType::SeriesCancel
        && message.type != MessageType::SeriesSkipReload
        && message.type != MessageType::SeriesStop
        && message.type != MessageType::SeriesAbort
        && message.type != MessageType::ClockSyncRequest) {
        seriesSession_.reset(seriesSession_.sessionId(), nowMs);
    }
    if (seriesSession_.state() != SeriesSessionState::Idle
        && message.type != MessageType::SeriesPrepare
        && message.type != MessageType::SeriesStart
        && message.type != MessageType::SeriesCancel
        && message.type != MessageType::SeriesSkipReload
        && message.type != MessageType::SeriesStop
        && message.type != MessageType::SeriesAbort
        && message.type != MessageType::ClockSyncRequest) {
        return Result::Busy;
    }
    if (message.type == MessageType::Pair) {
        if (message.group == 0) {
            return Result::Invalid;
        }
        if (role_ != Role::Free && !ownLeader) {
            return Result::Busy;
        }
        role_ = Role::Follower;
        owner_ = source;
        leaderBoot_ = message.boot;
        group_ = message.group;
#ifdef PRESTATIR_CLOCK_TRIAL
        // Publish the new role promptly instead of waiting up to one announcement period.
        lastAnnouncementMs_ = nowMs - 1000;
#endif
        lastLeaderMs_ = nowMs;
        return Result::Ok;
    }
    if (message.type == MessageType::Identify) {
        if (!ownLeader && (role_ != Role::Free || message.group != 0)) {
            return Result::Busy;
        }
        identifying_ = true;
        identifyStartedMs_ = nowMs;
        if (ownLeader) {
            lastLeaderMs_ = nowMs;
        }
        return Result::Ok;
    }
    if (message.type == MessageType::SeriesPrepare) {
        if (!ownLeader) {
            return Result::NotMember;
        }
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
        if (!ownLeader) {
            return Result::NotMember;
        }
        return seriesSession_.cancel(message.sessionId, nowMs) ? Result::Ok : Result::Busy;
    }
    if (message.type == MessageType::SeriesStart) {
        if (!ownLeader) {
            return Result::NotMember;
        }
        const uint32_t leadMs = message.startAtMs - nowMs;
        if (leadMs < seriesStartMinLeadMs || leadMs > 0x7fffffffUL) {
            return Result::Invalid;
        }
        if (!seriesSession_.schedule(message.sessionId, nowMs, message.startAtMs)) {
            return Result::Busy;
        }
        output_ = Output::Waiting;
        identifying_ = false;
        lastLeaderMs_ = nowMs;
        return Result::Ok;
    }
    if (message.type == MessageType::SeriesSkipReload) {
        if (!ownLeader) {
            return Result::NotMember;
        }
        const uint32_t leadMs = message.startAtMs - nowMs;
        if (leadMs < seriesStartMinLeadMs || leadMs > 0x7fffffffUL) return Result::Invalid;
        if (!seriesSession_.scheduleSkipReload(message.sessionId, nowMs, message.startAtMs)) {
            return Result::Busy;
        }
        lastLeaderMs_ = nowMs;
        return Result::Ok;
    }
    if (message.type == MessageType::SeriesStop) {
        if (!ownLeader) {
            return Result::NotMember;
        }
        const uint32_t leadMs = message.startAtMs - nowMs;
        if (leadMs < seriesStartMinLeadMs || leadMs > 0x7fffffffUL) return Result::Invalid;
        if (!seriesSession_.scheduleStop(message.sessionId, nowMs, message.startAtMs)) return Result::Busy;
        lastLeaderMs_ = nowMs;
        return Result::Ok;
    }
    if (message.type == MessageType::SeriesAbort) {
        if (!ownLeader) return Result::NotMember;
        if (!abortSeries(message.sessionId, nowMs)) return Result::Busy;
        lastLeaderMs_ = nowMs;
        return Result::Ok;
    }
    if (message.type == MessageType::ClockSyncRequest) {
        if (!ownLeader) {
            return Result::NotMember;
        }
        lastLeaderMs_ = nowMs;
        return Result::Ok;
    }
    if (!ownLeader) {
        return Result::NotMember;
    }
    lastLeaderMs_ = nowMs;
    if (message.type == MessageType::Release) {
        resetMembership(nowMs);
    } else if (message.type == MessageType::GreenOn || message.type == MessageType::GreenOff) {
        output_ = message.type == MessageType::GreenOn ? Output::Green : Output::Off;
        identifying_ = false;
    } else {
        return Result::Invalid;
    }
    return Result::Ok;
}

void GroupController::receive(const MacAddress& source, const GroupMessage& message,
                              uint32_t nowMs, uint32_t receivedMs) {
    const uint32_t radioReceivedMs = receivedMs == UINT32_MAX ? nowMs : receivedMs;
    if (source == self_) {
        return;
    }
    if (message.type == MessageType::Announcement) {
        auto* peer = observe(source, nowMs);
        if (peer) {
            peer->boot = message.boot;
            peer->protocolVersion = message.protocolVersion;
            peer->compatible = message.protocolVersion == groupProtocolVersion;
            peer->role = static_cast<Role>(message.value);
            peer->group = message.group;
            peer->owner = message.owner;
            peer->battery = message.battery;
            applyNameChunk(*peer, nameAssembly_[peer - peers_], message);
        }
        if (role_ == Role::Follower && source == owner_ && message.boot == leaderBoot_
            && message.group == group_ && message.value == static_cast<uint8_t>(Role::Leader)) {
            if (message.protocolVersion == groupProtocolVersion) {
                lastLeaderMs_ = nowMs;
            } else {
                resetMembership(nowMs);
            }
        }
        return;
    }
    if (message.protocolVersion != groupProtocolVersion) {
        return;
    }
    if (message.targetBoot != boot_) {
        return;
    }
    if (message.type == MessageType::ClockSyncReply) {
        if (role_ != Role::Leader || message.group != group_) {
            return;
        }
        auto* member = findMember(source);
        if (!member || !member->paired || member->boot != message.boot
            || member->clockSequence != message.sequence
            || member->clockSentMs != message.clockT1Ms
            || nowMs - member->clockSentMs >= clockExchangeTimeoutMs) {
            return;
        }
        if (message.value == static_cast<uint8_t>(Result::Ok)) {
            member->clockSync.addSample(message.clockT1Ms, message.clockT2Ms,
                                        message.clockT3Ms, radioReceivedMs);
        }
        member->clockSequence = 0;
        return;
    }
    if (message.type == MessageType::Ack) {
        if (operation_.running && (operation_.rollingBack || confirmationsPending(operation_))
            && nowMs - operation_.startedMs >= operationTimeoutMs(operation_)) {
            update(nowMs);
        }
        if (operation_.running && message.sequence == operation_.sequence
            && message.group == operation_.group) {
            for (size_t i = 0; i < operation_.count; ++i) {
                const auto& target = operation_.targets[i];
                const Confirmation confirmation = operation_.rollingBack
                    ? target.rollbackConfirmation : target.confirmation;
                if (target.mac == source && target.boot == message.boot
                    && confirmation == Confirmation::Pending) {
                    applyAck(i, static_cast<Result>(message.value));
                    finishOperation(nowMs);
                    return;
                }
            }
        }
        resolvePendingSeriesStop(source, message, static_cast<Result>(message.value));
        return;
    }
    if (message.sequence == 0 || message.owner != source) {
        return;
    }
    Receipt* receipt = nullptr;
    for (auto& candidate : receipts_) {
        if (candidate.used && candidate.mac == source) {
            receipt = &candidate;
            break;
        }
    }
    if (!receipt) {
        // Only displace an old sequence barrier for a recently observed sender.
        const auto* peer = findPeer(source);
        const bool observed = peer && peer->compatible && peer->boot == message.boot
            && nowMs - peer->lastSeenMs < peerExpiryMs
            && (message.type != MessageType::Pair
                || (peer->role == Role::Leader && peer->group == message.group && peer->owner == source));
        uint32_t oldestAge = leaseMs;
        for (auto& candidate : receipts_) {
            if (!candidate.used) {
                receipt = &candidate;
                break;
            }
            const uint32_t age = nowMs - candidate.touchedMs;
            if (observed && age >= oldestAge && canForgetPeer(candidate.mac)) {
                receipt = &candidate;
                oldestAge = age;
            }
        }
        if (receipt) {
            *receipt = Receipt{};
            receipt->used = true;
            receipt->mac = source;
        }
    }
    Result result = Result::Full;
    if (receipt) {
        receipt->touchedMs = nowMs;
        if (receipt->boot == message.boot && receipt->sequence == message.sequence) {
            result = receipt->result;
            if (result == Result::Ok && message.type != MessageType::Release
                && !(role_ == Role::Follower && owner_ == source
                    && leaderBoot_ == message.boot && group_ == message.group)
                && !(message.type == MessageType::Identify && role_ == Role::Free && message.group == 0)) {
                result = Result::NotMember;
            }
        } else if (receipt->boot == message.boot && message.sequence < receipt->sequence) {
            result = Result::Stale;
        } else {
            result = applyRequest(source, message, nowMs);
            // A refused request from a rebooted master must not erase the old sequence barrier.
            if (receipt->sequence == 0 || receipt->boot == message.boot || result == Result::Ok) {
                receipt->boot = message.boot;
                receipt->sequence = message.sequence;
                receipt->result = result;
            }
        }
    }
    GroupMessage ack;
    ack.type = message.type == MessageType::ClockSyncRequest
        ? MessageType::ClockSyncReply : MessageType::Ack;
    ack.value = static_cast<uint8_t>(result);
    ack.targetBoot = message.boot;
    ack.group = message.group;
    ack.sequence = message.sequence;
    if (message.type == MessageType::ClockSyncRequest) {
        ack.clockT1Ms = message.clockT1Ms;
        ack.clockT2Ms = radioReceivedMs;
        ack.clockT3Ms = nowMs;
    }
    transmit(source, ack);
}

bool GroupController::ledOverride(uint32_t nowMs, uint8_t& red, uint8_t& green) const {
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

void GroupController::setName(const char* name) {
    memset(name_, 0, sizeof(name_));
    if (name) strncpy(name_, name, sizeof(name_) - 1);
    const size_t length = strlen(name_);
    nameChunkCount_ = static_cast<uint8_t>((length + nameChunkBytes - 1) / nameChunkBytes);
    nextNameChunk_ = 0;
}

void GroupController::setBrightness(uint8_t redPercent, uint8_t greenPercent) {
    ownRedPercent_ = redPercent;
    ownGreenPercent_ = greenPercent;
}

void GroupController::ledBrightness(uint8_t& redPercent, uint8_t& greenPercent) const {
    const bool followed = role_ == Role::Follower && groupBrightnessKnown_;
    redPercent = followed ? groupRedPercent_ : ownRedPercent_;
    greenPercent = followed ? groupGreenPercent_ : ownGreenPercent_;
}

} // namespace prestatir
