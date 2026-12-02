#include "../../src/Group/GroupController.h"

#include <assert.h>
#include <stdio.h>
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

    void pair(uint32_t now = 1100) {
        discover(now - 100);
        leader.execute(Action::Create, {}, 1, now);
        leader.execute(Action::Pair, b, 2, now);
        pump(now);
        assert(node.role() == Role::Follower);
        assert(leader.operation().result == Result::Ok);
        assert(leader.members()[0].paired);
        discover(now + 1000);
    }
};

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
    GroupMessage decoded;
    assert(decodeGroupMessage(bytes, sizeof(bytes), decoded));
    assert(decoded.boot == message.boot && decoded.owner == message.owner
        && decoded.sequence == 20 && decoded.type == MessageType::GreenOn);
    assert(bytes[8] == 0x78 && bytes[11] == 0x12);
    assert(!decodeGroupMessage(bytes, sizeof(bytes) - 1, decoded));
    bytes[4] = 1;
    assert(!decodeGroupMessage(bytes, sizeof(bytes), decoded));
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

int main() {
    testProtocol();
    testPairingAndExclusivity();
    testIdentifyRestoresAndDoesNotRestartOnRetry();
    testGroupGreenAndRelease();
    testLostAckAndStaleCommand();
    testTimeoutRetainsUncertainMember();
    testOffWithoutConfirmationAndLeaseExpiry();
    testRebootAndCapacity();
    testLeaseWrapAndExpiredRetry();
    testReleaseAckLossAndLateAck();
    testRejectedRebootDoesNotResetSequenceBarrier();
    puts("Group protocol tests passed");
}
