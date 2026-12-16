#include "../../src/Group/GroupController.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <vector>

using namespace prestatir;

struct Frame {
    MacAddress source;
    MacAddress target;
    GroupMessage message;
};

struct Link : GroupTransport {
    MacAddress self;
    std::vector<Frame>& frames;
    Link(MacAddress address, std::vector<Frame>& network) : self(address), frames(network) {}
    bool send(const MacAddress& target, const GroupMessage& message) override {
        frames.push_back({self, target, message});
        return true;
    }
};

struct Network {
    std::vector<Frame> frames;
    MacAddress a{1, 2, 3, 4, 5, 6};
    MacAddress b{1, 2, 3, 4, 5, 7};
    MacAddress c{1, 2, 3, 4, 5, 8};
    Link al{a, frames}, bl{b, frames}, cl{c, frames};
    GroupController leader, node, other;

    Network() {
        leader.begin(a, 100, al);
        node.begin(b, 200, bl);
        other.begin(c, 300, cl);
    }

    void pump(uint32_t now, bool dropAck = false) {
        for (size_t processed = 0; !frames.empty(); ++processed) {
            assert(processed < 100);
            const Frame frame = frames.front();
            frames.erase(frames.begin());
            if (dropAck && frame.message.type == MessageType::Ack) continue;
            const bool broadcast = frame.target.bytes[0] == 0xff;
            if (broadcast || frame.target == a) leader.receive(frame.source, frame.message, now);
            if (broadcast || frame.target == b) node.receive(frame.source, frame.message, now);
            if (broadcast || frame.target == c) other.receive(frame.source, frame.message, now);
        }
    }

    void discover(uint32_t now = 1000) {
        leader.update(now);
        node.update(now);
        other.update(now);
        pump(now);
    }

    void synchronizeClock(uint32_t masterSend, uint32_t offset,
                          uint32_t forwardMs, uint32_t processingMs, uint32_t returnMs) {
        const bool sent = leader.synchronizeClocks(masterSend);
        if (!sent) {
            fprintf(stderr, "Clock request refused at %u: action=%s running=%d uncertain=%d\n",
                    masterSend, actionName(leader.operation().action),
                    leader.operation().running, leader.seriesUncertain());
        }
        assert(sent);
        for (size_t processed = 0; !frames.empty(); ++processed) {
            assert(processed < 100);
            const Frame frame = frames.front();
            frames.erase(frames.begin());
            if (frame.message.type == MessageType::ClockSyncRequest
                && (frame.target == b || frame.target == c)) {
                const uint32_t peerReceive = masterSend + forwardMs + offset;
                const uint32_t peerSend = peerReceive + processingMs + 20;
                auto& receiver = frame.target == b ? node : other;
                receiver.receive(frame.source, frame.message, peerSend, peerReceive);
            } else if (frame.message.type == MessageType::ClockSyncReply && frame.target == a) {
                const uint32_t masterReceive = masterSend + forwardMs + processingMs + 20 + returnMs;
                leader.receive(frame.source, frame.message, masterReceive + 15, masterReceive);
            } else {
                pump(masterSend);
            }
        }
    }

    void pair(uint32_t now = 1100, bool includeOther = false) {
        discover(now - 100);
        leader.execute(Action::Create, {}, 1, now);
        leader.execute(Action::Pair, b, 2, now);
        pump(now);
        assert(node.role() == Role::Follower);
        assert(leader.operation().result == Result::Ok);
        assert(leader.members()[0].paired);
        if (includeOther) {
            leader.execute(Action::Pair, c, 3, now);
            pump(now);
        }
        discover(now + 1000);
    }
};

void testRosterExpiryAndReboot() {
    network::Roster<GroupPeer, GroupMember, 1, 1> roster;
    const MacAddress leader{2, 0, 0, 0, 0, 1};
    const MacAddress first{2, 0, 0, 0, 0, 2};
    const MacAddress second{2, 0, 0, 0, 0, 3};
    bool added;
    auto* peer = roster.observe(first, UINT32_MAX - 4, added);
    assert(added && peer);
    peer->boot = 10;
    peer->compatible = true;
    peer->role = Role::Follower;
    peer->owner = leader;
    peer->group = 17;
    auto* member = roster.reserve(*peer);
    assert(member && !roster.reachable(*member, leader, 17, 1, 10));
    member->paired = true;
    assert(roster.reachable(*member, leader, 17, 4, 10));
    assert(!roster.reachable(*member, leader, 18, 4, 10));
    assert(!roster.observe(second, 4, added) && !added);
    roster.expire(5, 10);
    assert(!roster.findPeer(first) && roster.contains(first));
    peer = roster.observe(second, 6, added);
    assert(added && peer && !peer->compatible && !peer->boot);
    assert(!roster.reserve(*peer));
    roster.expire(16, 10);
    peer = roster.observe(first, 17, added);
    assert(added && peer);
    peer->boot = 11;
    peer->compatible = true;
    peer->role = Role::Follower;
    peer->owner = leader;
    peer->group = 17;
    assert(roster.reserve(*peer) == member && member->boot == 10);
    assert(!roster.reachable(*member, leader, 17, 17, 10));
}

void testProtocol() {
    GroupMessage message;
    message.type = MessageType::GreenOn;
    message.boot = 0x12345678;
    message.targetBoot = 200;
    message.group = 10;
    message.sequence = 20;
    message.owner = MacAddress{1, 2, 3, 4, 5, 6};
    uint8_t bytes[groupPacketSize];
    encodeGroupMessage(message, bytes);
    const uint8_t reference[50] = {
        'P', 'V', '2', 'G', 9, 4, 0, 0,
        0x78, 0x56, 0x34, 0x12, 200, 0, 0, 0,
        10, 0, 0, 0, 20, 0, 0, 0, 1, 2, 3, 4, 5, 6
    };
    assert(sizeof(bytes) == sizeof(reference) && memcmp(bytes, reference, sizeof(bytes)) == 0);
    GroupMessage decoded;
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.boot == message.boot && decoded.owner == message.owner
        && decoded.sequence == 20 && decoded.type == MessageType::GreenOn);
    assert(bytes[8] == 0x78 && bytes[11] == 0x12);
    assert(!decodeGroupMessage(bytes, sizeof(bytes) - 1, decoded));
    bytes[4] = 1;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));

    message.type = MessageType::SeriesPrepare;
    message.sessionId = 99;
    message.seriesConfig = {7000, 2000, 3000, 4};
    encodeGroupMessage(message, bytes);
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.type == MessageType::SeriesPrepare && decoded.sessionId == 99);
    assert(decoded.seriesConfig.reloadMs == 7000 && decoded.seriesConfig.redMs == 2000
        && decoded.seriesConfig.greenMs == 3000 && decoded.seriesConfig.repetitions == 4);
    bytes[47] = 1;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));

    message.type = MessageType::SeriesCancel;
    message.seriesConfig = {0, 0, 0, 0};
    encodeGroupMessage(message, bytes);
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.type == MessageType::SeriesCancel && decoded.sessionId == 99);

    message.type = MessageType::ClockSyncRequest;
    message.sessionId = 0;
    message.clockT1Ms = 0xfffffff0;
    encodeGroupMessage(message, bytes);
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.type == MessageType::ClockSyncRequest && decoded.clockT1Ms == 0xfffffff0);

    message.type = MessageType::ClockSyncReply;
    message.value = static_cast<uint8_t>(Result::Ok);
    message.clockT2Ms = 0x10;
    message.clockT3Ms = 0x12;
    encodeGroupMessage(message, bytes);
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.clockT1Ms == 0xfffffff0 && decoded.clockT2Ms == 0x10
        && decoded.clockT3Ms == 0x12);

    message.type = MessageType::SeriesStart;
    message.sessionId = 99;
    message.startAtMs = 0x10;
    message.clockT1Ms = message.clockT2Ms = message.clockT3Ms = 0;
    encodeGroupMessage(message, bytes);
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.type == MessageType::SeriesStart && decoded.sessionId == 99
        && decoded.startAtMs == 0x10);
    bytes[4] = 3;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));

    message.type = MessageType::Announcement;
    message.sessionId = 0;
    message.startAtMs = 0;
    encodeGroupMessage(message, bytes);
    bytes[4] = 3;
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.protocolVersion == 3 && decoded.type == MessageType::Announcement);
    bytes[4] = 4;
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.protocolVersion == 4 && decoded.type == MessageType::Announcement);
    bytes[4] = 5;
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.protocolVersion == 5 && decoded.type == MessageType::Announcement);

    message.protocolVersion = groupProtocolVersion;
    message.type = MessageType::SeriesSkipReload;
    message.sessionId = 99;
    message.startAtMs = 123456;
    encodeGroupMessage(message, bytes);
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.type == MessageType::SeriesSkipReload && decoded.sessionId == 99
        && decoded.startAtMs == 123456);
    message.type = MessageType::SeriesStop;
    encodeGroupMessage(message, bytes);
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.type == MessageType::SeriesStop && decoded.sessionId == 99
        && decoded.startAtMs == 123456);
    bytes[4] = 5;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));
    message.type = MessageType::SeriesAbort;
    message.startAtMs = 0;
    encodeGroupMessage(message, bytes);
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.type == MessageType::SeriesAbort && decoded.sessionId == 99);
}

void testPairingAndExclusivity() {
    Network n;
    n.pair();
    n.other.execute(Action::Create, {}, 1, 2200);
    n.other.execute(Action::Pair, n.b, 2, 2200);
    n.pump(2200);
    assert(n.other.operation().result == Result::Busy);
    assert(n.node.owner() == n.a);
    n.node.execute(Action::Create, {}, 3, 2300);
    assert(n.node.operation().result == Result::Busy);
}

void testOldProtocolIsVisibleButCannotJoin() {
    Network n;
    GroupMessage oldAnnouncement;
    oldAnnouncement.protocolVersion = 3;
    oldAnnouncement.type = MessageType::Announcement;
    oldAnnouncement.boot = n.node.boot();
    oldAnnouncement.value = static_cast<uint8_t>(Role::Free);
    n.leader.receive(n.b, oldAnnouncement, 1000);
    assert(n.leader.peers()[0].active);
    assert(!n.leader.peers()[0].compatible);
    oldAnnouncement.protocolVersion = 4;
    n.leader.receive(n.b, oldAnnouncement, 1001);
    assert(n.leader.peers()[0].active);
    assert(!n.leader.peers()[0].compatible);

    n.leader.execute(Action::Create, {}, 1, 1000);
    n.leader.execute(Action::Pair, n.b, 2, 1001);
    assert(n.leader.operation().result == Result::Unavailable);
    assert(n.node.role() == Role::Free);
}

void testIdentifyRestoresAndDoesNotRestartOnRetry() {
    Network n;
    n.discover();
    n.leader.execute(Action::Identify, n.b, 1, 1100);
    const Frame request = n.frames.back();
    n.pump(1100, true);
    uint8_t red = 5, green = 5;
    assert(n.node.ledOverride(1100, red, green) && red == 0 && green == 255);
    assert(n.node.ledOverride(1400, red, green) && green == 0);
    n.node.receive(request.source, request.message, 2700);
    n.pump(2700);
    assert(!n.node.ledOverride(3100, red, green));
    assert(!n.leader.operation().running);
    n.leader.execute(Action::Create, {}, 2, 3200);
    n.leader.execute(Action::Identify, n.b, 3, 3201);
    n.pump(3201);
    assert(n.leader.operation().result == Result::Ok);
}

void testGroupGreenAndRelease() {
    Network n;
    n.pair();
    n.leader.execute(Action::GreenOn, {}, 3, 2200);
    n.pump(2200);
    assert(n.leader.greenOn() && n.node.greenOn() && !n.other.greenOn());
    assert(n.leader.operation().count == 2);
    n.leader.execute(Action::Identify, n.b, 4, 2300);
    n.pump(2300);
    uint8_t red = 0, green = 0;
    assert(n.node.ledOverride(4400, red, green) && green == 255);
    n.leader.execute(Action::GreenOff, {}, 5, 4500);
    n.pump(4500);
    assert(n.node.ledOverride(4500, red, green) && red == 0 && green == 0);
    n.leader.execute(Action::Dissolve, {}, 6, 4600);
    n.pump(4600);
    assert(n.leader.role() == Role::Free && n.node.role() == Role::Free);
    assert(!n.node.ledOverride(4600, red, green));
}

void testLostAckAndStaleCommand() {
    Network n;
    n.pair();
    n.leader.execute(Action::GreenOn, {}, 3, 2200);
    const Frame old = n.frames.back();
    n.pump(2200, true);
    assert(n.node.greenOn() && n.leader.operation().running);
    n.leader.update(2500);
    n.pump(2500);
    assert(!n.leader.operation().running && n.leader.operation().result == Result::Ok);
    n.leader.execute(Action::GreenOff, {}, 4, 2600);
    n.pump(2600);
    n.node.receive(old.source, old.message, 2700);
    assert(!n.node.greenOn());
}

void testTimeoutRetainsUncertainMember() {
    Network n;
    n.discover();
    n.leader.execute(Action::Create, {}, 1, 1100);
    n.leader.execute(Action::Pair, n.b, 2, 1100);
    n.pump(1100, true);
    n.leader.update(4100);
    assert(n.leader.operation().result == Result::Timeout);
    assert(n.leader.members()[0].used && !n.leader.members()[0].paired);
    n.leader.execute(Action::GreenOn, {}, 3, 4200);
    assert(n.leader.operation().result == Result::Unavailable && !n.leader.greenOn());
    n.leader.execute(Action::Dissolve, {}, 4, 4300);
    n.pump(4300);
    assert(n.leader.role() == Role::Free && n.node.role() == Role::Free);
}

void testOffWithoutConfirmationAndLeaseExpiry() {
    Network n;
    n.pair();
    n.leader.execute(Action::GreenOn, {}, 3, 2200);
    n.pump(2200);
    n.leader.update(13000);
    n.frames.clear();
    n.leader.execute(Action::GreenOn, {}, 4, 13001);
    assert(n.leader.operation().result == Result::Unavailable);
    n.leader.execute(Action::GreenOff, {}, 5, 13002);
    n.frames.clear();
    n.leader.update(16002);
    assert(n.leader.operation().targets[0].confirmation == Confirmation::Confirmed);
    assert(n.leader.operation().targets[1].confirmation == Confirmation::Unconfirmed);
    assert(n.node.greenOn() && !n.leader.greenOn());
    n.node.update(2200 + GroupController::leaseMs);
    assert(n.node.role() == Role::Free && !n.node.greenOn());
}

void testRebootAndCapacity() {
    Network n;
    n.pair();
    GroupController rebooted;
    rebooted.begin(n.b, 201, n.bl);
    n.leader.execute(Action::GreenOn, {}, 3, 2200);
    const Frame old = n.frames.back();
    rebooted.receive(old.source, old.message, 2200);
    assert(!rebooted.greenOn() && rebooted.role() == Role::Free);
    n.frames.clear();
    rebooted.update(2300);
    n.pump(2300);
    n.leader.execute(Action::Unpair, n.b, 4, 2400);
    assert(!n.leader.members()[0].used);

    for (uint8_t i = 0; i < 5; ++i) {
        GroupMessage announcement;
        announcement.boot = 500 + i;
        MacAddress mac{1, 1, 1, 1, 1, i};
        n.leader.receive(mac, announcement, 3000 + i * 4000);
        n.leader.execute(Action::Pair, mac, 10 + i, 3000 + i * 4000);
        if (i < 4) {
            n.leader.update(6000 + i * 4000);
            assert(n.leader.operation().result == Result::Timeout);
        } else {
            assert(n.leader.operation().result == Result::Full);
        }
        n.frames.clear();
    }
}

void testLeaseWrapAndExpiredRetry() {
    Network n;
    n.pair(0xfffff000);
    n.leader.execute(Action::GreenOn, {}, 3, 0xfffff800);
    const Frame request = n.frames.back();
    n.pump(0xfffff800);
    n.frames.clear();
    n.node.update(static_cast<uint32_t>(0xfffff800U + GroupController::leaseMs));
    assert(n.node.role() == Role::Free && !n.node.greenOn());
    n.node.receive(request.source, request.message, 120000);
    assert(!n.node.greenOn());
    assert(n.frames.back().message.value == static_cast<uint8_t>(Result::NotMember));
}

void testReleaseAckLossAndLateAck() {
    Network n;
    n.pair();
    n.leader.execute(Action::Unpair, n.b, 3, 2200);
    n.pump(2200, true);
    assert(n.node.role() == Role::Free);
    n.leader.update(2500);
    n.pump(2500);
    assert(!n.leader.members()[0].used && n.leader.operation().result == Result::Ok);

    n.discover(3000);
    n.leader.execute(Action::Pair, n.b, 4, 3100);
    n.pump(3100, true);
    n.leader.update(6100);
    n.frames.clear();
    n.leader.execute(Action::Unpair, n.b, 5, 6200);
    const Frame release = n.frames.back();
    n.pump(6200);
    GroupMessage late;
    late.type = MessageType::Ack;
    late.boot = 200;
    late.targetBoot = 100;
    late.group = release.message.group;
    late.sequence = release.message.sequence - 1;
    n.leader.receive(n.b, late, 6300);
    assert(!n.leader.members()[0].used);
}

void testRejectedRebootDoesNotResetSequenceBarrier() {
    Network n;
    n.pair();
    n.leader.execute(Action::GreenOn, {}, 3, 2200);
    const Frame on = n.frames.back();
    n.pump(2200);
    n.leader.execute(Action::GreenOff, {}, 4, 2300);
    n.pump(2300);
    GroupMessage rebootedPair = on.message;
    rebootedPair.type = MessageType::Pair;
    rebootedPair.boot = 101;
    rebootedPair.sequence = 1;
    n.node.receive(n.a, rebootedPair, 2400);
    assert(n.frames.back().message.value == static_cast<uint8_t>(Result::Busy));
    n.node.receive(on.source, on.message, 2500);
    assert(!n.node.greenOn());
    assert(n.frames.back().message.value == static_cast<uint8_t>(Result::Stale));
}

void testSeriesPreparationAndRetry() {
    Network n;
    n.pair();
    const SeriesConfig config{1000, 2000, 3000, 2};
    n.leader.execute(Action::GreenOn, {}, 6, 2200);
    n.pump(2200);
    assert(n.leader.greenOn() && n.node.greenOn());

    n.leader.prepareSeries(700, config, 7, 2300);
    assert(n.leader.operation().result == Result::Unavailable);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Idle);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);

    n.synchronizeClock(2400, 120, 6, 2, 6);
    n.synchronizeClock(2500, 122, 6, 2, 6);
    n.synchronizeClock(2600, 118, 6, 2, 6);
    n.leader.prepareSeries(700, config, 8, 2700);
    assert(n.leader.operation().running);
    assert(n.leader.operation().count == 2);
    n.pump(2700, true);
    assert(n.node.seriesSession().state() == SeriesSessionState::Prepared);
    assert(n.leader.operation().running);

    n.leader.update(3000);
    n.pump(3000);
    assert(!n.leader.operation().running);
    assert(n.leader.operation().result == Result::Ok);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Prepared);
    assert(!n.leader.greenOn() && !n.node.greenOn());
    assert(n.node.seriesSession().sessionId() == 700);
    assert(n.node.seriesSession().engine().config().greenMs == 3000);

    n.leader.prepareSeries(700, config, 9, 3100);
    n.pump(3100);
    assert(n.leader.operation().result == Result::Ok);
    assert(n.leader.seriesSession().sessionId() == 700);
    assert(n.node.seriesSession().sessionId() == 700);

    n.leader.prepareSeries(700, {1000, 2000, 4000, 2}, 10, 3200);
    assert(n.leader.operation().result == Result::Busy);
    n.leader.prepareSeries(701, {0, 0, 0, 1}, 11, 3300);
    assert(n.leader.operation().result == Result::Invalid);
    assert(n.node.seriesSession().sessionId() == 700);

    n.leader.cancelSeries(700, 12, 3400);
    assert(n.leader.operation().running);
    n.pump(3400, true);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
    assert(n.leader.operation().running);
    n.leader.update(3700);
    n.pump(3700);
    assert(!n.leader.operation().running);
    assert(n.leader.operation().result == Result::Ok);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Idle);

    n.leader.prepareSeries(702, config, 13, 4000);
    n.pump(4000);
    assert(!n.leader.operation().running && n.leader.operation().result == Result::Ok);
    assert(n.leader.seriesPreparedConfirmed());
    assert(n.node.seriesSession().state() == SeriesSessionState::Prepared);
    n.leader.execute(Action::Dissolve, {}, 14, 4100);
    assert(n.leader.operation().result == Result::Busy);
    assert(n.leader.role() == Role::Leader && n.node.role() == Role::Follower);
    n.leader.stopSeries(702, 4101);
    n.pump(4101);
    assert(!n.leader.operation().running && n.leader.operation().result == Result::Ok);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Idle);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
    n.leader.execute(Action::Unpair, n.b, 16, 4102);
    n.pump(4102);
    assert(!n.leader.members()[0].used && n.node.role() == Role::Free);
    n.leader.execute(Action::Dissolve, {}, 17, 4103);
    n.pump(4103);
    assert(n.leader.role() == Role::Free && n.node.role() == Role::Free);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Idle);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
}

void testSeriesPreparationRollsBackUncertainTargets() {
    Network n;
    n.pair();
    n.synchronizeClock(2300, 120, 6, 2, 6);
    n.synchronizeClock(2400, 122, 6, 2, 6);
    n.synchronizeClock(2500, 118, 6, 2, 6);

    n.leader.prepareSeries(701, {1000, 2000, 3000, 2}, 7, 2600);
    n.pump(2600, true);
    assert(n.leader.operation().running);
    assert(n.node.seriesSession().state() == SeriesSessionState::Prepared);

    n.leader.update(2600 + GroupController::seriesPrepareTimeoutMs);
    assert(n.leader.operation().running && n.leader.operation().rollingBack);
    assert(n.leader.operation().rollbackAttempted);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Idle);
    n.pump(2600 + GroupController::seriesPrepareTimeoutMs);

    const auto& operation = n.leader.operation();
    assert(!operation.running && !operation.rollingBack);
    assert(operation.result == Result::Timeout && operation.rollbackComplete);
    assert(operation.targets[1].confirmation == Confirmation::Unconfirmed);
    assert(operation.targets[1].rollbackConfirmation == Confirmation::Confirmed);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
}

void testSeriesPreparationDoesNotCancelAnotherSession() {
    Network n;
    n.pair();
    n.synchronizeClock(2300, 120, 6, 2, 6);
    n.synchronizeClock(2400, 122, 6, 2, 6);
    n.synchronizeClock(2500, 118, 6, 2, 6);
    // Keep the injected request newer than the clock-sync receipt, but older than the next prepare.
    n.leader.execute(Action::Create, {}, 99, 2540);
    assert(n.leader.operation().result == Result::Busy);
    GroupMessage occupiedSession;
    occupiedSession.type = MessageType::SeriesPrepare;
    occupiedSession.boot = n.leader.boot();
    occupiedSession.targetBoot = n.node.boot();
    occupiedSession.group = n.leader.group();
    occupiedSession.sequence = 6;
    occupiedSession.owner = n.leader.self();
    occupiedSession.sessionId = 999;
    occupiedSession.seriesConfig = {1000, 1000, 2000, 1};
    n.node.receive(n.a, occupiedSession, 2550);
    n.frames.clear();
    assert(n.node.seriesSession().sessionId() == 999);

    n.leader.prepareSeries(701, {1000, 2000, 3000, 2}, 7, 2600);
    n.pump(2600);

    const auto& operation = n.leader.operation();
    assert(!operation.running && operation.result == Result::Busy);
    assert(operation.rollbackAttempted && operation.rollbackComplete);
    assert(!operation.targets[1].rollbackRequired);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Idle);
    assert(n.node.seriesSession().sessionId() == 999);
}

void testSeriesStartUsesMemberClockOffsetAndFutureDeadline() {
    Network n;
    n.pair();
    n.synchronizeClock(2300, 120, 6, 2, 6);
    n.synchronizeClock(2400, 122, 6, 2, 6);
    n.synchronizeClock(2500, 118, 6, 2, 6);
    n.leader.prepareSeries(701, {1000, 2000, 3000, 2}, 7, 2600);
    n.pump(2600);
    assert(n.leader.operation().result == Result::Ok);

    n.leader.startSeries(8, 2700);
    assert(n.leader.operation().running);
    n.pump(2700);

    const auto& operation = n.leader.operation();
    assert(operation.running && operation.result == Result::Ok);
    assert(operation.startAtMs == 2700 + GroupController::seriesStartLeadMs);
    assert(operation.targets[1].startAtMs == operation.startAtMs + 120);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Scheduled);
    assert(n.node.seriesSession().state() == SeriesSessionState::Scheduled);
    assert(n.leader.seriesSession().localStartMs() == operation.startAtMs);
    assert(n.node.seriesSession().localStartMs() == operation.targets[1].startAtMs);

    n.leader.update(operation.startAtMs - 1);
    n.node.update(operation.targets[1].startAtMs - 1);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Scheduled);
    assert(n.node.seriesSession().state() == SeriesSessionState::Scheduled);
    n.leader.update(operation.startAtMs);
    n.node.update(operation.targets[1].startAtMs);
    assert(!operation.running);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Running);
    assert(n.node.seriesSession().state() == SeriesSessionState::Running);
    n.leader.update(operation.startAtMs + 11000);
    n.node.update(operation.targets[1].startAtMs + 11000);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Finished);
    assert(n.node.seriesSession().state() == SeriesSessionState::Finished);
    const uint32_t finishedAt = operation.startAtMs + 11001;
    n.leader.execute(Action::Dissolve, {}, 9, finishedAt);
    n.pump(finishedAt);
    assert(n.leader.role() == Role::Free && n.node.role() == Role::Free);
}

void testFinishedSeriesReturnsToStandbyOnCancel() {
    Network n;
    n.pair();
    n.synchronizeClock(2300, 120, 6, 2, 6);
    n.synchronizeClock(2400, 122, 6, 2, 6);
    n.synchronizeClock(2500, 118, 6, 2, 6);
    n.leader.prepareSeries(701, {1000, 2000, 3000, 2}, 7, 2600);
    n.pump(2600);
    n.leader.startSeries(8, 2700);
    n.pump(2700);
    const auto& operation = n.leader.operation();
    const uint32_t leaderStart = operation.startAtMs;
    const uint32_t nodeStart = operation.targets[1].startAtMs;
    n.leader.update(leaderStart);
    n.node.update(nodeStart);
    n.leader.update(leaderStart + 11000);
    n.node.update(nodeStart + 11000);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Finished);
    assert(n.node.seriesSession().state() == SeriesSessionState::Finished);
    assert(n.leader.seriesSession().engine().state() == SeriesState::Finished);

    n.leader.cancelSeries(701, 9, leaderStart + 11100);
    n.pump(leaderStart + 11100);
    assert(!n.leader.operation().running && n.leader.operation().result == Result::Ok);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Idle);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
    assert(n.leader.seriesSession().engine().state() == SeriesState::Idle);
    assert(n.node.seriesSession().engine().state() == SeriesState::Idle);
    assert(!n.leader.seriesUncertain());

    // Une nouvelle préparation reste possible, avec une autre session.
    n.synchronizeClock(leaderStart + 11300, 120, 6, 2, 6);
    n.synchronizeClock(leaderStart + 11500, 122, 6, 2, 6);
    n.synchronizeClock(leaderStart + 11700, 118, 6, 2, 6);
    n.leader.prepareSeries(702, {1000, 2000, 3000, 2}, 10, leaderStart + 11800);
    n.pump(leaderStart + 11800);
    assert(n.leader.operation().result == Result::Ok);
    assert(n.node.seriesSession().state() == SeriesSessionState::Prepared);
}

void testSeriesStartRollsBackWhenAcknowledgementIsLost() {
    Network n;
    n.pair();
    n.synchronizeClock(2300, 120, 6, 2, 6);
    n.synchronizeClock(2400, 122, 6, 2, 6);
    n.synchronizeClock(2500, 118, 6, 2, 6);
    n.leader.prepareSeries(701, {1000, 2000, 3000, 2}, 7, 2600);
    n.pump(2600);

    n.leader.startSeries(8, 2700);
    n.pump(2700, true);
    assert(n.node.seriesSession().state() == SeriesSessionState::Scheduled);

    n.leader.update(2950);
    assert(n.leader.operation().running && n.leader.operation().rollingBack);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Idle);
    n.pump(2950);

    const auto& operation = n.leader.operation();
    assert(!operation.running && operation.rollbackComplete);
    assert(operation.result == Result::Timeout);
    assert(operation.targets[1].confirmation == Confirmation::Unconfirmed);
    assert(operation.targets[1].rollbackConfirmation == Confirmation::Confirmed);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
}

void testRejectedStartCancelsThePreparedMember() {
    Network n;
    n.pair();
    n.synchronizeClock(2300, 120, 6, 2, 6);
    n.synchronizeClock(2400, 122, 6, 2, 6);
    n.synchronizeClock(2500, 118, 6, 2, 6);
    n.leader.prepareSeries(701, {1000, 2000, 3000, 2}, 7, 2600);
    n.pump(2600);
    n.leader.startSeries(8, 2700);
    GroupMessage rejected;
    rejected.type = MessageType::Ack;
    rejected.boot = n.node.boot();
    rejected.targetBoot = n.leader.boot();
    rejected.group = n.leader.group();
    rejected.sequence = n.leader.operation().sequence;
    rejected.value = static_cast<uint8_t>(Result::Invalid);
    n.frames.clear();
    n.leader.receive(n.b, rejected, 2701);
    assert(n.leader.operation().rollingBack);
    n.pump(2701);
    assert(n.leader.operation().rollbackComplete);
    assert(n.leader.operation().targets[1].rollbackRequired);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
}

void testUnconfirmedRollbackBlocksFurtherCommands() {
    Network n;
    n.pair();
    n.synchronizeClock(2300, 120, 6, 2, 6);
    n.synchronizeClock(2400, 122, 6, 2, 6);
    n.synchronizeClock(2500, 118, 6, 2, 6);
    n.leader.prepareSeries(701, {1000, 2000, 3000, 2}, 7, 2600);
    n.pump(2600);
    n.leader.startSeries(8, 2700);
    n.pump(2700, true);
    n.leader.update(2950);
    n.frames.clear();
    n.leader.update(5950);
    assert(n.leader.seriesUncertain());
    assert(!n.leader.operation().rollbackComplete);
    n.leader.execute(Action::Dissolve, {}, 9, 8701);
    assert(n.leader.operation().result == Result::Unavailable);
    n.leader.prepareSeries(702, {1000, 2000, 3000, 2}, 10, 8702);
    assert(n.leader.operation().result == Result::Unavailable);
    assert(n.leader.seriesUncertain());
}

void testLateStartAcknowledgementDoesNotConfirmStart() {
    Network n;
    n.pair();
    n.synchronizeClock(2300, 120, 6, 2, 6);
    n.synchronizeClock(2400, 122, 6, 2, 6);
    n.synchronizeClock(2500, 118, 6, 2, 6);
    n.leader.prepareSeries(701, {1000, 2000, 3000, 2}, 7, 2600);
    n.pump(2600);
    n.leader.startSeries(8, 2700);
    const uint32_t sequence = n.leader.operation().sequence;
    n.pump(2700, true);
    GroupMessage late;
    late.type = MessageType::Ack;
    late.boot = n.node.boot();
    late.targetBoot = n.leader.boot();
    late.group = n.leader.group();
    late.sequence = sequence;
    late.value = static_cast<uint8_t>(Result::Ok);
    n.leader.receive(n.b, late, 2950);
    assert(n.leader.operation().rollingBack);
    assert(n.leader.operation().result == Result::Timeout);
    n.pump(2950);
    assert(n.leader.operation().rollbackComplete);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
}

void testSeriesStartRequiresFreshClockAndPreparedSession() {
    Network n;
    n.pair();
    n.leader.startSeries(1, 2000);
    assert(n.leader.operation().result == Result::Busy);

    n.synchronizeClock(2300, 120, 6, 2, 6);
    n.synchronizeClock(2400, 122, 6, 2, 6);
    n.synchronizeClock(2500, 118, 6, 2, 6);
    n.leader.prepareSeries(701, {1000, 2000, 3000, 2}, 2, 2600);
    n.pump(2600);
    n.leader.startSeries(3, 4700);
    assert(n.leader.operation().result == Result::Unavailable);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Prepared);
    assert(n.node.seriesSession().state() == SeriesSessionState::Prepared);
}

void prepareAndStart(Network& n, uint32_t now, bool includeOther = false) {
    n.pair(now - 1600, includeOther);
    n.synchronizeClock(now - 400, 120, 6, 2, 6);
    n.synchronizeClock(now - 300, 122, 6, 2, 6);
    n.synchronizeClock(now - 200, 118, 6, 2, 6);
    n.leader.prepareSeries(701, {60000, 2000, 3000, 2}, 7, now - 100);
    n.pump(now - 100);
    n.leader.startSeries(8, now);
    n.pump(now);
    assert(n.leader.operation().result == Result::Ok);
}

void testSkipReloadRequiresReachableMembersAndConfirmsAll() {
    Network n;
    prepareAndStart(n, 2700);
    const uint32_t startAt = n.leader.operation().startAtMs;
    n.leader.update(startAt);
    n.node.update(n.leader.operation().targets[1].startAtMs);
    assert(n.leader.seriesSession().engine().state() == SeriesState::Reloading);
    assert(n.node.seriesSession().engine().state() == SeriesState::Reloading);

    n.leader.skipSeriesReload(9, startAt + 200);
    n.pump(startAt + 200);
    assert(n.leader.operation().running && n.leader.operation().result == Result::Ok);
    const uint32_t skipAt = n.leader.operation().startAtMs;
    const uint32_t peerSkipAt = n.leader.operation().targets[1].startAtMs;
    n.leader.update(skipAt - 1);
    n.node.update(peerSkipAt - 1);
    assert(n.leader.seriesSession().engine().state() == SeriesState::Reloading);
    assert(n.node.seriesSession().engine().state() == SeriesState::Reloading);
    n.leader.update(skipAt);
    n.node.update(peerSkipAt);
    assert(!n.leader.operation().running);
    assert(n.leader.seriesSession().engine().state() == SeriesState::Red);
    assert(n.node.seriesSession().engine().state() == SeriesState::Red);
    assert(!n.leader.seriesUncertain());

    Network offline;
    prepareAndStart(offline, 2700);
    const uint32_t offlineStart = offline.leader.operation().startAtMs;
    offline.leader.update(offlineStart);
    offline.leader.update(offlineStart + 11000);
    assert(offline.leader.seriesSession().engine().state() == SeriesState::Reloading);
    offline.leader.skipSeriesReload(9, offlineStart + 11000);
    assert(offline.leader.operation().result == Result::Unavailable);
    assert(offline.leader.seriesSession().engine().state() == SeriesState::Reloading);
}

void testStopAndReprepareSameDiscipline() {
    Network n;
    prepareAndStart(n, 2700);
    n.leader.stopSeries(9, 3000);
    n.pump(3000);
    const uint32_t stopAt = n.leader.operation().startAtMs;
    const uint32_t peerStopAt = n.leader.operation().targets[1].startAtMs;
    assert(n.leader.operation().running);
    n.leader.update(stopAt - 1);
    n.node.update(peerStopAt - 1);
    assert(n.leader.seriesSession().state() != SeriesSessionState::Finished);
    assert(n.node.seriesSession().state() != SeriesSessionState::Finished);
    n.leader.update(stopAt);
    n.node.update(peerStopAt);
    assert(!n.leader.operation().running && n.leader.operation().result == Result::Ok);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Finished);
    assert(n.node.seriesSession().state() == SeriesSessionState::Finished);
    assert(!n.leader.seriesUncertain());

    n.leader.prepareSeries(702, {60000, 2000, 3000, 2}, 10, peerStopAt + 1);
    n.pump(peerStopAt + 1);
    assert(n.leader.operation().result == Result::Ok);
    assert(n.leader.seriesPreparedConfirmed());
    assert(n.leader.seriesSession().sessionId() == 702);
    assert(n.node.seriesSession().sessionId() == 702);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Prepared);
    assert(n.node.seriesSession().state() == SeriesSessionState::Prepared);
}

void testUnconfirmedStopRetriesWhenMemberReturns() {
    Network n;
    prepareAndStart(n, 2700);
    n.leader.stopSeries(9, 3000);
    n.frames.clear();
    n.leader.update(3250);
    n.frames.clear();
    n.leader.update(6250);
    assert(!n.leader.operation().running);
    assert(n.leader.operation().targets[1].confirmation == Confirmation::Unconfirmed);
    assert(n.leader.seriesUncertain());
    assert(!n.leader.synchronizeClocks(6500));

    n.leader.update(13000);
    n.frames.clear();
    assert(n.leader.seriesUncertain());
    GroupMessage announcement;
    announcement.type = MessageType::Announcement;
    announcement.boot = n.node.boot();
    announcement.value = static_cast<uint8_t>(Role::Follower);
    announcement.group = n.leader.group();
    announcement.owner = n.leader.self();
    n.leader.receive(n.b, announcement, 13100);
    n.leader.update(13100);
    bool resentStop = false;
    for (const auto& frame : n.frames) {
        if (frame.target == n.b && frame.message.type == MessageType::SeriesAbort) {
            resentStop = true;
        }
    }
    assert(resentStop);
    n.pump(13100);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
    assert(!n.leader.seriesUncertain());
    assert(n.leader.operation().targets[1].rollbackConfirmation == Confirmation::Confirmed);
}

void testClockSyncExchangeAndQuality() {
    Network n;
    n.pair();
    n.synchronizeClock(2300, 120, 6, 2, 6);
    assert(!n.leader.synchronizeClocks(2300));
    n.synchronizeClock(2400, 122, 6, 2, 6);
    n.synchronizeClock(2500, 118, 6, 2, 6);

    ClockQuality quality{};
    assert(n.leader.clockQuality(n.b, 2534, 1000, 20, 8, quality));
    assert(quality.offsetMs == 120 && quality.roundTripMs == 12);
    assert(quality.uncertaintyMs == 8 && quality.sampleCount == 3);
    assert(!n.leader.clockQuality(n.b, 4000, 100, 20, 8, quality));
    assert(!n.leader.clockQuality(n.b, 2534, 1000, 20, 7, quality));
    assert(!n.node.synchronizeClocks(2534));

    assert(n.leader.synchronizeClocks(2600));
    const GroupMessage staleRequest = n.frames.back().message;
    n.frames.clear();
    assert(!n.leader.synchronizeClocks(2700));
    n.leader.update(3600);
    GroupMessage lateReply;
    lateReply.type = MessageType::ClockSyncReply;
    lateReply.value = static_cast<uint8_t>(Result::Ok);
    lateReply.boot = 200;
    lateReply.targetBoot = n.leader.boot();
    lateReply.group = n.leader.group();
    lateReply.sequence = staleRequest.sequence;
    lateReply.clockT1Ms = staleRequest.clockT1Ms;
    lateReply.clockT2Ms = staleRequest.clockT1Ms + 126;
    lateReply.clockT3Ms = lateReply.clockT2Ms + 2;
    n.leader.receive(n.b, lateReply, 3610);
    assert(n.leader.clockQuality(n.b, 3610, 2000, 20, 8, quality));
    assert(quality.sampleCount == 3);
}

void testRadioTimestampAtCounterLimit() {
    Network n;
    n.pair(UINT32_MAX - 1500);
    n.synchronizeClock(UINT32_MAX - 234, 28, 6, 2, 6);
    n.synchronizeClock(UINT32_MAX - 134, 28, 6, 2, 6);
    // Both T2 and T4 fall on the last tick, before their respective queues drain.
    n.synchronizeClock(UINT32_MAX - 34, 28, 6, 2, 6);
    ClockQuality quality{};
    assert(n.leader.clockQuality(n.b, 15, 2000, 20, 8, quality));
    assert(quality.sampleCount == 3 && quality.offsetMs == 28 && quality.roundTripMs == 12);
}

void testTimedStartRetriesOnceWithoutMovingDeadline() {
    Network n;
    prepareAndStart(n, 2700);
    n.leader.stopSeries(9, 2800);
    n.pump(2800);
    n.leader.update(3300);
    n.node.update(3420);
    n.leader.prepareSeries(702, {60000, 2000, 3000, 2}, 10, 3500);
    n.pump(3500);
    n.leader.startSeries(11, 3600);
    const uint32_t deadline = n.leader.operation().startAtMs;
    const uint32_t sequence = n.leader.operation().sequence;
    n.pump(3600, true);
    n.leader.update(3699);
    assert(n.frames.empty());
    n.leader.update(3700);
    assert(n.frames.size() == 1);
    assert(n.frames[0].message.sequence == sequence);
    assert(n.frames[0].message.startAtMs == deadline + 120);
    n.pump(3700, true);
    n.leader.update(3800);
    assert(n.frames.empty());
    n.leader.update(3850);
    assert(n.leader.operation().rollingBack);
    assert(n.leader.operation().result == Result::Timeout);
    n.pump(3850);
    assert(n.leader.operation().rollbackComplete);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Idle);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
}

void testMissingSkipAckStopsBeforeTheScheduledRed() {
    Network n;
    prepareAndStart(n, 2700);
    n.leader.update(3200);
    n.node.update(3320);
    n.leader.skipSeriesReload(9, 3400);
    n.pump(3400, true);
    n.leader.update(3650);
    assert(n.leader.operation().rollingBack);
    n.pump(3650);
    assert(n.leader.operation().rollbackComplete);
    n.leader.update(4000);
    n.node.update(4120);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Idle);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
}

void testLostSkipOrderIsRetriedAt100MsForTheOriginal500MsDeadline() {
    Network n;
    prepareAndStart(n, 2700);
    n.leader.update(3200);
    n.node.update(3320);
    n.leader.skipSeriesReload(9, 3400);
    const uint32_t sequence = n.leader.operation().sequence;
    assert(n.leader.operation().startAtMs == 3900);
    n.frames.clear();
    n.leader.update(3499);
    assert(n.frames.empty());
    n.leader.update(3500);
    assert(n.frames.size() == 1);
    assert(n.frames[0].message.sequence == sequence);
    assert(n.frames[0].message.startAtMs == 4020);
    n.pump(3500);
    assert(n.leader.operation().targets[1].confirmation == Confirmation::Confirmed);
    assert(n.leader.operation().running);
    n.leader.update(3899);
    n.node.update(4019);
    assert(n.node.seriesSession().engine().state() == SeriesState::Reloading);
    n.leader.update(3900);
    n.node.update(4020);
    assert(n.leader.seriesSession().engine().state() == SeriesState::Red);
    assert(n.node.seriesSession().engine().state() == SeriesState::Red);
    assert(!n.leader.operation().running);
}

void testMissingStopAckCancelsTheDeferredStop() {
    Network n;
    prepareAndStart(n, 2700);
    n.leader.update(3200);
    n.node.update(3320);
    n.leader.stopSeries(9, 3400);
    n.pump(3400, true);
    n.leader.update(3649);
    assert(!n.leader.operation().rollingBack);
    n.leader.update(3650);
    assert(n.leader.operation().rollingBack);
    n.pump(3650);
    assert(n.leader.operation().rollbackComplete);
    assert(n.leader.operation().result == Result::Timeout);
    n.node.update(4020);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
}

void testClockAcquisitionThenBlockedPoll() {
    Network n;
    n.pair();
    const auto poll = [&](uint32_t now) {
        const bool sent = n.leader.synchronizeClocks(now, ClockPoll::Acquisition);
        if (sent) n.pump(now);
        return sent;
    };
    assert(poll(2200));
    assert(!poll(2349));
    assert(poll(2350));
    assert(poll(2500));
    assert(poll(2650));
    assert(poll(2800));
    assert(!poll(3249));
    n.leader.prepareSeries(704, {60000, 2000, 3000, 1}, 7, 3250);
    assert(!poll(3250));
    n.pump(3251);
    assert(poll(3275));
    assert(!poll(3724));
    assert(poll(3725));
}

void testClockSyncResumesAfterAllScheduledActionAcks() {
    Network n;
    n.pair();
    n.synchronizeClock(2300, 120, 6, 2, 6);
    n.synchronizeClock(2400, 120, 6, 2, 6);
    n.synchronizeClock(2500, 120, 6, 2, 6);
    n.leader.prepareSeries(704, {60000, 2000, 3000, 1}, 7, 2600);
    n.pump(2600);
    n.leader.startSeries(8, 2700);
    n.pump(2700, true);
    assert(!n.leader.synchronizeClocks(2750));
    n.leader.update(2800);
    n.pump(2800);
    assert(n.leader.operation().running);
    assert(n.leader.operation().targets[1].confirmation == Confirmation::Confirmed);
    n.synchronizeClock(2900, 120, 6, 2, 6);
    assert(n.leader.operation().startAtMs == 3200);
    n.leader.update(3200);
    n.node.update(3320);
    assert(n.leader.seriesSession().engine().state() == SeriesState::Reloading);
    assert(n.node.seriesSession().engine().state() == SeriesState::Reloading);
}

void testStopWithStaleClocksFallsBackToImmediateRecovery() {
    Network n;
    prepareAndStart(n, 2700);
    n.leader.update(3200);
    n.node.update(3320);
    n.leader.stopSeries(9, 5000);
    assert(n.leader.operation().rollingBack);
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    assert(strcmp(n.leader.operation().refusal, "samples") == 0);
    assert(n.leader.operation().refusedMember == n.b);
    assert(n.leader.operation().clockDiagnostics.expired >= 3);
#endif
    assert(n.leader.operation().result == Result::Unavailable);
    n.pump(5000);
    assert(n.leader.operation().rollbackComplete);
    assert(!n.leader.seriesUncertain());
    assert(n.leader.seriesSession().state() == SeriesSessionState::Idle);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
}

void testRejectedTimedActionAbortsWithoutWaitingForOtherAcks() {
    Network n;
    n.pair();
    n.leader.execute(Action::Pair, n.c, 3, 2200);
    n.pump(2200);
    n.discover(3300);
    n.synchronizeClock(3400, 120, 6, 2, 6);
    n.synchronizeClock(3500, 120, 6, 2, 6);
    n.synchronizeClock(3600, 120, 6, 2, 6);
    n.leader.prepareSeries(703, {60000, 2000, 3000, 1}, 7, 3700);
    n.pump(3700);
    n.leader.startSeries(8, 3800);
    GroupMessage rejected;
    rejected.type = MessageType::Ack;
    rejected.boot = n.other.boot();
    rejected.targetBoot = n.leader.boot();
    rejected.group = n.leader.group();
    rejected.sequence = n.leader.operation().sequence;
    rejected.value = static_cast<uint8_t>(Result::Invalid);
    n.leader.receive(n.c, rejected, 3801);
    assert(n.leader.operation().rollingBack);
    n.pump(3801);
    assert(n.leader.operation().rollbackComplete);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
    assert(n.other.seriesSession().state() == SeriesSessionState::Idle);
}

void testLateRecoveryStopsAnAlreadyStartedSeries() {
    Network n;
    prepareAndStart(n, 2700);
    n.leader.update(3200);
    n.node.update(3320);
    n.leader.skipSeriesReload(9, 3400);
    n.pump(3400, true);
    n.node.update(4020);
    assert(n.node.seriesSession().engine().state() == SeriesState::Red);
    n.leader.update(4100);
    assert(n.leader.operation().rollingBack);
    n.pump(4220);
    assert(n.leader.operation().rollbackComplete);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Finished);
    assert(n.node.seriesSession().state() == SeriesSessionState::Finished);
}

void rebootMember(Network& n, uint32_t boot, uint32_t now) {
    n.node = GroupController{};
    n.node.begin(n.b, boot, n.bl);
    n.node.update(now);
    n.pump(now);
}

void testRecoveryPreservesGroupAndRequiresANewPreparation() {
    Network n;
    prepareAndStart(n, 2700, true);
    n.discover(66000);
    assert(n.leader.seriesSession().engine().state() == SeriesState::Green);
    const uint32_t group = n.leader.group();
    rebootMember(n, 201, 66100);
    assert(n.leader.members()[0].boot == 200);
    n.leader.stopSeries(9, 66200);
    n.pump(66200);
    n.leader.update(69200);
    n.frames.clear();
    assert(n.leader.seriesUncertain());
    assert(n.leader.seriesRecoveryAvailable(69300));
    n.leader.recoverSeries(10, 69300);
    assert(n.leader.operation().recoveryPairing);
    for (const auto& frame : n.frames) {
        assert(frame.message.type == MessageType::Pair || frame.message.type == MessageType::SeriesAbort);
        uint8_t bytes[groupPacketSize];
        GroupMessage decoded;
        encodeGroupMessage(frame.message, bytes);
        assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    }
    n.pump(69300);
    assert(!n.leader.operation().running && n.leader.operation().result == Result::Ok);
    assert(!n.leader.seriesUncertain() && !n.leader.seriesPreparedConfirmed());
    assert(n.leader.group() == group && n.node.group() == group && n.other.group() == group);
    assert(n.leader.members()[0].paired && n.leader.members()[0].boot == 201);
    assert(n.leader.members()[1].paired && n.leader.members()[1].boot == 300);
    assert(n.leader.seriesSession().state() == SeriesSessionState::Finished);
    assert(n.other.seriesSession().state() == SeriesSessionState::Finished);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
    n.leader.prepareSeries(702, {60000, 2000, 3000, 2}, 11, 69301);
    assert(n.leader.operation().result == Result::Unavailable);
    n.discover(69400);
    n.synchronizeClock(69500, 120, 6, 2, 6);
    n.synchronizeClock(69600, 122, 6, 2, 6);
    n.synchronizeClock(69700, 118, 6, 2, 6);
    n.leader.prepareSeries(702, {60000, 2000, 3000, 2}, 12, 69800);
    n.pump(69800);
    assert(n.leader.seriesPreparedConfirmed());
    assert(n.leader.seriesSession().state() == SeriesSessionState::Prepared);
    assert(n.node.seriesSession().state() == SeriesSessionState::Prepared);
    assert(n.other.seriesSession().state() == SeriesSessionState::Prepared);
}

void testRecoveryPairRetriesAndStopAckBarrier() {
    Network n;
    prepareAndStart(n, 2700);
    n.leader.update(3200);
    rebootMember(n, 201, 3500);
    n.leader.recoverSeries(9, 3600);
    const auto pair = n.frames.front();
    n.pump(3600, true);
    assert(n.leader.operation().running && n.leader.operation().recoveryPairing);
    assert(!n.leader.members()[0].paired);
    n.leader.update(3899);
    assert(n.frames.empty());
    n.leader.update(3900);
    assert(n.frames.size() == 1 && n.frames.front().message.type == MessageType::Pair);
    const auto retry = n.frames.front();
    assert(retry.message.sequence == pair.message.sequence && retry.message.targetBoot == 201);
    n.frames.clear();
    n.node.receive(retry.source, retry.message, 3900);
    const auto pairAck = n.frames.front();
    n.frames.clear();
    n.leader.receive(pairAck.source, pairAck.message, 3900);
    assert(!n.leader.operation().recoveryPairing);
    assert(n.leader.operation().sequence != pair.message.sequence);
    n.leader.receive(pairAck.source, pairAck.message, 3901);
    assert(n.leader.seriesUncertain());
    assert(n.leader.operation().targets[1].confirmation == Confirmation::Pending);
    n.pump(3901, true);
    n.leader.update(6900);
    n.frames.clear();
    assert(!n.leader.operation().running && n.leader.operation().result == Result::Timeout);
    assert(n.leader.seriesUncertain());
    n.discover(7000);
    assert(n.leader.seriesRecoveryAvailable(7000));
    n.leader.recoverSeries(10, 7001);
    assert(!n.leader.operation().recoveryPairing);
    n.pump(7001);
    assert(n.leader.operation().result == Result::Ok && !n.leader.seriesUncertain());
    assert(n.leader.seriesSession().state() == SeriesSessionState::Idle);
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
}

void testRecoveryRefusesMissingOrForeignMembers() {
    for (bool foreign : {false, true}) {
        Network n;
        prepareAndStart(n, 2700);
        n.leader.update(3200);
        if (foreign) {
            GroupMessage announcement;
            announcement.boot = 201;
            announcement.value = static_cast<uint8_t>(Role::Follower);
            announcement.group = 99;
            announcement.owner = n.c;
            n.leader.receive(n.b, announcement, 15000);
        } else {
            n.leader.update(15000);
        }
        n.frames.clear();
        assert(!n.leader.seriesRecoveryAvailable(15001));
        n.leader.recoverSeries(9, 15001);
        assert(n.leader.operation().result == Result::Unavailable);
        assert(n.leader.members()[0].boot == 200);
        assert(n.frames.empty());
        assert(n.leader.seriesSession().state() == SeriesSessionState::Running);
    }
}

void testRebootDuringRecoveryDoesNotClearUncertainty() {
    Network n;
    prepareAndStart(n, 2700);
    n.leader.update(3200);
    rebootMember(n, 201, 3500);
    n.leader.recoverSeries(9, 3600);
    const auto pair = n.frames.front();
    n.frames.clear();
    n.node.receive(pair.source, pair.message, 3600);
    const auto pairAck = n.frames.front();
    n.frames.clear();
    n.leader.receive(pairAck.source, pairAck.message, 3600);
    const auto stop = n.frames.front();
    n.frames.clear();
    n.node.receive(stop.source, stop.message, 3601);
    const auto stopAck = n.frames.front();
    n.frames.clear();
    rebootMember(n, 202, 3700);
    n.leader.receive(stopAck.source, stopAck.message, 3701);
    assert(!n.leader.operation().running && n.leader.operation().result == Result::Unavailable);
    assert(n.leader.seriesUncertain());
    assert(n.node.role() == Role::Free);
    assert(n.leader.seriesRecoveryAvailable(3702));
}

void testRefusedRecoveryKeepsTheMemberAndUncertainty() {
    Network n;
    prepareAndStart(n, 2700, true);
    n.discover(3500);
    rebootMember(n, 201, 3501);
    n.leader.recoverSeries(9, 3600);
    GroupMessage refused;
    refused.type = MessageType::Ack;
    refused.boot = 201;
    refused.targetBoot = n.leader.boot();
    refused.group = n.leader.group();
    refused.sequence = n.leader.operation().sequence;
    refused.value = static_cast<uint8_t>(Result::Busy);
    n.leader.receive(n.b, refused, 3601);
    n.pump(3602);
    assert(!n.leader.operation().running && n.leader.operation().result == Result::Busy);
    assert(n.leader.seriesUncertain());
    assert(n.leader.members()[0].used && !n.leader.members()[0].paired);
    assert(n.other.seriesSession().state() == SeriesSessionState::Idle);
    assert(!n.leader.synchronizeClocks(3700));
}

void testBrightnessIsCarriedBySeriesPreparationOnly() {
    GroupMessage message;
    message.type = MessageType::SeriesPrepare;
    message.boot = 5;
    message.group = 9;
    message.sequence = 3;
    message.sessionId = 7;
    message.seriesConfig = {1000, 2000, 3000, 2};
    message.redPercent = 80;
    message.greenPercent = 60;
    uint8_t bytes[groupPacketSize];
    encodeGroupMessage(message, bytes);
    GroupMessage decoded;
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.redPercent == 80 && decoded.greenPercent == 60);
    bytes[47] = minBrightnessPercent - 1;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));
    bytes[47] = 80;
    bytes[48] = 101;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));
    bytes[48] = 60;
    bytes[49] = 1;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));

    message.type = MessageType::SeriesCancel;
    encodeGroupMessage(message, bytes);
    assert(bytes[47] == 0 && bytes[48] == 0);
    bytes[47] = 80;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));
}

void testFollowerAppliesTheLeaderBrightnessAfterPreparation() {
    Network n;
    n.pair();
    n.leader.setBrightness(80, 60);
    uint8_t red = 0, green = 0;
    n.node.ledBrightness(red, green);
    assert(red == 100 && green == 100);
    n.leader.ledBrightness(red, green);
    assert(red == 80 && green == 60);

    n.synchronizeClock(2400, 120, 6, 2, 6);
    n.synchronizeClock(2500, 122, 6, 2, 6);
    n.synchronizeClock(2600, 118, 6, 2, 6);
    n.leader.prepareSeries(700, SeriesConfig{1000, 2000, 3000, 2}, 8, 2700);
    n.pump(2700);
    assert(n.node.seriesSession().state() == SeriesSessionState::Prepared);
    n.node.ledBrightness(red, green);
    assert(red == 80 && green == 60);

    n.leader.stopSeries(9, 3000);
    n.pump(3000);
    n.leader.execute(Action::Dissolve, {}, 10, 3100);
    n.pump(3100);
    assert(n.node.role() == Role::Free);
    n.node.ledBrightness(red, green);
    assert(red == 100 && green == 100);
}

void testGroupAnnouncementDoesNotCarryNames() {
    GroupMessage message;
    message.boot = 1;
    uint8_t bytes[groupPacketSize];
    encodeGroupMessage(message, bytes);
    for (size_t i = 34; i < 47; ++i) assert(bytes[i] == 0);
    bytes[35] = 1;
    bytes[37] = 'A';
    GroupMessage decoded;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));
}

void testBatteryAnnouncementEncodingAndOldVersion() {
    GroupMessage message;
    message.boot = 123;
    message.battery.state = BatteryState::Normal;
    message.battery.millivolts = 3800;
    message.battery.percent = 50;
    uint8_t bytes[groupPacketSize];
    encodeGroupMessage(message, bytes);
    GroupMessage decoded;
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.battery == message.battery);
    bytes[33] = 101;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));
    encodeGroupMessage(message, bytes);
    bytes[30] = 255;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));
    encodeGroupMessage(message, bytes);
    bytes[34] = 1;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));
    message.protocolVersion = 6;
    encodeGroupMessage(message, bytes);
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    Network n;
    n.leader.receive(n.b, decoded, 1000);
    assert(n.leader.peers()[0].active && !n.leader.peers()[0].compatible);
}

void testCriticalBatteryOnlyStopsTheAffectedIndicator() {
    for (int weakLeader = 0; weakLeader < 2; ++weakLeader) {
        Network n;
        prepareAndStart(n, 2700, true);
        const uint32_t start = n.leader.operation().startAtMs;
        n.leader.update(start);
        n.node.update(start + 120);
        n.other.update(start + 120);
        n.pump(start + 120);
        n.leader.update(start + 62000);
        n.node.update(start + 62120);
        n.other.update(start + 62120);
        n.pump(start + 62120);
        assert(n.leader.seriesSession().engine().state() == SeriesState::Green);
        assert(n.node.seriesSession().engine().state() == SeriesState::Green);
        auto& weak = weakLeader ? n.leader : n.node;
        BatteryStatus critical;
        critical.state = BatteryState::Shutdown;
        critical.millivolts = 3400;
        critical.percent = 3;
        n.frames.clear();
        weak.setBatteryStatus(critical, start + 62200);
        weak.update(start + 62201);
        assert(weak.seriesSession().engine().state() == SeriesState::Finished);
        for (const auto& frame : n.frames) assert(frame.message.type == MessageType::Announcement);
        n.pump(start + 62201);
        assert(n.other.seriesSession().engine().state() == SeriesState::Green);
        assert((weakLeader ? n.node : n.leader).seriesSession().engine().state() == SeriesState::Green);
        if (!weakLeader) {
            bool reported = false;
            for (size_t i = 0; i < GroupController::maxPeers; ++i) {
                if (n.leader.peers()[i].mac == n.b) {
                    reported = n.leader.peers()[i].battery.state == BatteryState::Shutdown;
                }
            }
            assert(reported);
        }
        n.leader.prepareSeries(702, {1000, 1000, 1000, 1}, 9, start + 62202);
        assert(n.leader.operation().result == Result::Unavailable);
        assert(n.other.seriesSession().engine().state() == SeriesState::Green);
    }
}

void testLowBatteryRejectsPreparationBeforeItsAnnouncement() {
    Network n;
    n.pair();
    n.synchronizeClock(2300, 120, 6, 2, 6);
    n.synchronizeClock(2400, 120, 6, 2, 6);
    n.synchronizeClock(2500, 120, 6, 2, 6);
    BatteryStatus low;
    low.state = BatteryState::Low;
    low.millivolts = 3400;
    low.percent = 3;
    n.node.setBatteryStatus(low, 2600);
    n.leader.prepareSeries(701, {1000, 1000, 1000, 1}, 7, 2600);
    n.pump(2600);
    assert(n.leader.operation().result == Result::Unavailable);
    assert(!n.leader.seriesPreparedConfirmed());
    assert(n.node.seriesSession().state() == SeriesSessionState::Idle);
    n.node.update(2700);
    n.pump(2700);
    n.frames.clear();
    n.leader.prepareSeries(702, {1000, 1000, 1000, 1}, 8, 2701);
    assert(n.leader.operation().result == Result::Unavailable && n.frames.empty());
}

void testLowBatteryMasterAllowsMembersToFinishAfterLeaseExpiry() {
    Network n;
    n.pair();
    n.synchronizeClock(2300, 120, 6, 2, 6);
    n.synchronizeClock(2400, 120, 6, 2, 6);
    n.synchronizeClock(2500, 120, 6, 2, 6);
    n.leader.prepareSeries(703, {60000, 1000, 180000, 1}, 7, 2600);
    n.pump(2600);
    n.leader.startSeries(8, 2700);
    n.pump(2700);
    const uint32_t memberStart = n.leader.operation().targets[1].startAtMs;
    n.leader.update(n.leader.operation().startAtMs);
    n.node.update(memberStart);
    n.pump(memberStart);
    BatteryStatus critical;
    critical.state = BatteryState::Shutdown;
    critical.millivolts = 3400;
    critical.percent = 3;
    n.leader.setBatteryStatus(critical, 3400);
    n.leader.update(3400);
    n.pump(3400);
    n.node.update(3400 + GroupController::leaseMs);
    assert(n.node.role() == Role::Follower);
    assert(n.node.seriesSession().engine().state() == SeriesState::Green);
    const uint32_t finish = memberStart + 60000 + 1000 + 180000;
    n.node.update(finish);
    assert(n.node.seriesSession().state() == SeriesSessionState::Finished);
    n.node.update(finish + 1);
    assert(n.node.role() == Role::Free);
}

void testReceiptRotationAfterInactivity() {
    Network n;
    GroupMessage pair;
    pair.type = MessageType::Pair;
    pair.targetBoot = 200;
    pair.group = 9;
    pair.sequence = 1;
    uint32_t now = 0xffff0000U;
    GroupMessage first;
    for (uint8_t i = 0; i < GroupController::maxPeers + 2; ++i) {
        pair.owner = MacAddress{2, 1, 2, 3, 4, i};
        pair.boot = 500 + i;
        if (i == 0) first = pair;
        if (i == GroupController::maxPeers) {
            n.node.receive(pair.owner, pair, now);
            assert(n.frames.back().message.value == static_cast<uint8_t>(Result::Full));
            now += GroupController::leaseMs;
            n.node.update(now);
        }
        GroupMessage announcement;
        announcement.boot = pair.boot;
        announcement.group = pair.group;
        announcement.value = static_cast<uint8_t>(Role::Leader);
        announcement.owner = pair.owner;
        n.node.receive(pair.owner, announcement, now);
        n.node.receive(pair.owner, pair, now);
        assert(n.node.role() == Role::Follower && n.node.owner() == pair.owner);
        GroupMessage release = pair;
        release.type = MessageType::Release;
        release.sequence++;
        n.node.receive(pair.owner, release, now);
        assert(n.node.role() == Role::Free);
        ++now;
    }
    n.node.receive(first.owner, first, now);
    assert(n.node.role() == Role::Free);
    GroupMessage freeAnnouncement;
    freeAnnouncement.boot = first.boot;
    n.node.receive(first.owner, freeAnnouncement, now);
    n.node.receive(first.owner, first, now);
    assert(n.node.role() == Role::Free);
}

int main() {
    testRosterExpiryAndReboot();
    testReceiptRotationAfterInactivity();
    testFinishedSeriesReturnsToStandbyOnCancel();
    testGroupAnnouncementDoesNotCarryNames();
    testBrightnessIsCarriedBySeriesPreparationOnly();
    testFollowerAppliesTheLeaderBrightnessAfterPreparation();
    testLowBatteryMasterAllowsMembersToFinishAfterLeaseExpiry();
    testLowBatteryRejectsPreparationBeforeItsAnnouncement();
    testBatteryAnnouncementEncodingAndOldVersion();
    testCriticalBatteryOnlyStopsTheAffectedIndicator();
    testProtocol();
    testPairingAndExclusivity();
    testOldProtocolIsVisibleButCannotJoin();
    testIdentifyRestoresAndDoesNotRestartOnRetry();
    testGroupGreenAndRelease();
    testLostAckAndStaleCommand();
    testTimeoutRetainsUncertainMember();
    testOffWithoutConfirmationAndLeaseExpiry();
    testRebootAndCapacity();
    testLeaseWrapAndExpiredRetry();
    testReleaseAckLossAndLateAck();
    testRejectedRebootDoesNotResetSequenceBarrier();
    testSeriesPreparationAndRetry();
    testSeriesPreparationRollsBackUncertainTargets();
    testSeriesPreparationDoesNotCancelAnotherSession();
    testSeriesStartUsesMemberClockOffsetAndFutureDeadline();
    testSeriesStartRollsBackWhenAcknowledgementIsLost();
    testRejectedStartCancelsThePreparedMember();
    testUnconfirmedRollbackBlocksFurtherCommands();
    testLateStartAcknowledgementDoesNotConfirmStart();
    testSeriesStartRequiresFreshClockAndPreparedSession();
    testSkipReloadRequiresReachableMembersAndConfirmsAll();
    testStopAndReprepareSameDiscipline();
    testUnconfirmedStopRetriesWhenMemberReturns();
    testClockSyncExchangeAndQuality();
    testRadioTimestampAtCounterLimit();
    testTimedStartRetriesOnceWithoutMovingDeadline();
    testMissingSkipAckStopsBeforeTheScheduledRed();
    testLostSkipOrderIsRetriedAt100MsForTheOriginal500MsDeadline();
    testMissingStopAckCancelsTheDeferredStop();
    testClockSyncResumesAfterAllScheduledActionAcks();
    testClockAcquisitionThenBlockedPoll();
    testStopWithStaleClocksFallsBackToImmediateRecovery();
    testRejectedTimedActionAbortsWithoutWaitingForOtherAcks();
    testLateRecoveryStopsAnAlreadyStartedSeries();
    testRecoveryPreservesGroupAndRequiresANewPreparation();
    testRecoveryPairRetriesAndStopAckBarrier();
    testRecoveryRefusesMissingOrForeignMembers();
    testRebootDuringRecoveryDoesNotClearUncertainty();
    testRefusedRecoveryKeepsTheMemberAndUncertainty();
    puts("Group protocol tests passed");
}
