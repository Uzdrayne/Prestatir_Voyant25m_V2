#include "GroupController.h"

namespace prestatir {
namespace {
constexpr uint32_t retryMs = 300;
constexpr uint32_t commandTimeoutMs = 3000;
const MacAddress broadcast{0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

MessageType messageType(Action action) {
    switch (action) {
        case Action::Pair: return MessageType::Pair;
        case Action::Unpair:
        case Action::Dissolve: return MessageType::Release;
        case Action::Identify: return MessageType::Identify;
        case Action::GreenOn: return MessageType::GreenOn;
        case Action::GreenOff: return MessageType::GreenOff;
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

void GroupController::transmit(const MacAddress& target, GroupMessage message) {
    message.boot = boot_;
    transport_->send(target, message); // Transport logs errors; pending commands are retried.
}

void GroupController::resetMembership() {
    role_ = Role::Free;
    owner_ = MacAddress{};
    leaderBoot_ = 0;
    group_ = 0;
    output_ = Output::Waiting;
    identifying_ = false;
}

void GroupController::update(uint32_t nowMs) {
    if (identifying_ && nowMs - identifyStartedMs_ >= 2000) {
        identifying_ = false;
    }
    if (role_ == Role::Follower && nowMs - lastLeaderMs_ >= leaseMs) {
        resetMembership();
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
        transmit(broadcast, message);
    }
    if (operation_.running) {
        if (nowMs - operation_.startedMs >= commandTimeoutMs) {
            for (size_t i = 0; i < operation_.count; ++i) {
                auto& target = operation_.targets[i];
                if (target.confirmation == Confirmation::Pending) {
                    target.confirmation = Confirmation::Unconfirmed;
                    target.result = Result::Timeout;
                }
            }
            finishOperation();
        } else if (nowMs - operation_.lastSendMs >= retryMs) {
            sendOperation(nowMs);
        }
    }
}

bool GroupController::memberReachable(const GroupMember& member, uint32_t nowMs) const {
    for (const auto& peer : peers_) {
        if (peer.active && peer.mac == member.mac && peer.boot == member.boot
            && nowMs - peer.lastSeenMs < peerExpiryMs
            && peer.role == Role::Follower && peer.group == group_ && peer.owner == self_) {
            return member.paired;
        }
    }
    return false;
}

void GroupController::execute(Action action, const MacAddress& target, uint32_t requestId, uint32_t nowMs) {
    // The application admits one HTTP command until its report is complete.
    operation_ = GroupOperation{};
    operation_.requestId = requestId;
    operation_.action = action;
    operation_.sequence = nextSequence();
    operation_.group = group_;
    operation_.startedMs = nowMs;
    if (role_ == Role::Follower) {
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
                if (!peer || !peer->boot || target == self_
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
    finishOperation();
}

void GroupController::sendOperation(uint32_t nowMs) {
    operation_.lastSendMs = nowMs;
    for (size_t i = 0; i < operation_.count; ++i) {
        const auto& target = operation_.targets[i];
        if (target.confirmation != Confirmation::Pending) {
            continue;
        }
        GroupMessage message;
        message.type = messageType(operation_.action);
        message.targetBoot = target.boot;
        message.group = operation_.group;
        message.sequence = operation_.sequence;
        message.owner = self_;
        transmit(target.mac, message);
    }
}

void GroupController::applyAck(size_t index, Result result) {
    auto& target = operation_.targets[index];
    target.result = result;
    target.confirmation = result == Result::Ok ? Confirmation::Confirmed : Confirmation::Rejected;
    auto* member = findMember(target.mac);
    if (operation_.action == Action::Pair && member) {
        if (result == Result::Ok) {
            member->paired = true;
        } else if (!member->paired) {
            *member = GroupMember{};
        }
    }
    if ((operation_.action == Action::Unpair || operation_.action == Action::Dissolve) && member
        && (result == Result::Ok || result == Result::NotMember)) {
        *member = GroupMember{};
    }
}

void GroupController::finishOperation() {
    for (size_t i = 0; i < operation_.count; ++i) {
        if (operation_.targets[i].confirmation == Confirmation::Pending) {
            return;
        }
    }
    operation_.running = false;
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
        resetMembership();
    }
}

Result GroupController::applyRequest(const MacAddress& source, const GroupMessage& message, uint32_t nowMs) {
    const bool ownLeader = role_ == Role::Follower && owner_ == source
        && leaderBoot_ == message.boot && group_ == message.group;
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
    if (!ownLeader) {
        return Result::NotMember;
    }
    lastLeaderMs_ = nowMs;
    if (message.type == MessageType::Release) {
        resetMembership();
    } else if (message.type == MessageType::GreenOn || message.type == MessageType::GreenOff) {
        output_ = message.type == MessageType::GreenOn ? Output::Green : Output::Off;
        identifying_ = false;
    } else {
        return Result::Invalid;
    }
    return Result::Ok;
}

void GroupController::receive(const MacAddress& source, const GroupMessage& message, uint32_t nowMs) {
    if (source == self_) {
        return;
    }
    if (message.type == MessageType::Announcement) {
        auto* peer = observe(source, nowMs);
        if (peer) {
            peer->boot = message.boot;
            peer->role = static_cast<Role>(message.value);
            peer->group = message.group;
            peer->owner = message.owner;
        }
        if (role_ == Role::Follower && source == owner_ && message.boot == leaderBoot_
            && message.group == group_ && message.value == static_cast<uint8_t>(Role::Leader)) {
            lastLeaderMs_ = nowMs;
        }
        return;
    }
    if (message.targetBoot != boot_) {
        return;
    }
    if (message.type == MessageType::Ack) {
        if (!operation_.running || message.sequence != operation_.sequence || message.group != operation_.group) {
            return;
        }
        for (size_t i = 0; i < operation_.count; ++i) {
            const auto& target = operation_.targets[i];
            if (target.mac == source && target.boot == message.boot
                && target.confirmation == Confirmation::Pending) {
                applyAck(i, static_cast<Result>(message.value));
                finishOperation();
                return;
            }
        }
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
        for (auto& candidate : receipts_) {
            if (!candidate.used) {
                receipt = &candidate;
                *receipt = Receipt{};
                receipt->used = true;
                receipt->mac = source;
                break;
            }
        }
    }
    Result result = Result::Full;
    if (receipt) {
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
    ack.type = MessageType::Ack;
    ack.value = static_cast<uint8_t>(result);
    ack.targetBoot = message.boot;
    ack.group = message.group;
    ack.sequence = message.sequence;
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

} // namespace prestatir
