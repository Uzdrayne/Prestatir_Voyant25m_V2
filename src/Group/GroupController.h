#pragma once

#include <stddef.h>
#include <stdint.h>

namespace prestatir {

struct MacAddress {
    uint8_t bytes[6]{};
    MacAddress() = default;
    MacAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint8_t e, uint8_t f)
        : bytes{a, b, c, d, e, f} {}
    bool operator==(const MacAddress& other) const;
    bool operator!=(const MacAddress& other) const { return !(*this == other); }
};

enum class Role : uint8_t { Free, Leader, Follower };
enum class MessageType : uint8_t { Announcement, Pair, Release, Identify, GreenOn, GreenOff, Ack };
enum class Action : uint8_t { Create, Pair, Unpair, Identify, GreenOn, GreenOff, Dissolve };
enum class Result : uint8_t { Ok, Busy, NotMember, Unavailable, Full, Stale, Invalid, Timeout };
enum class Confirmation : uint8_t { Pending, Confirmed, Rejected, Unconfirmed };

struct GroupMessage {
    MessageType type = MessageType::Announcement;
    uint8_t value = 0;
    uint32_t boot = 0;
    uint32_t targetBoot = 0;
    uint32_t group = 0;
    uint32_t sequence = 0;
    MacAddress owner;
};

constexpr size_t groupPacketSize = 30;
void encodeGroupMessage(const GroupMessage& message, uint8_t* data);
bool decodeGroupMessage(const uint8_t* data, size_t size, GroupMessage& message);

class GroupTransport {
public:
    virtual ~GroupTransport() = default;
    virtual bool send(const MacAddress& target, const GroupMessage& message) = 0;
};

struct GroupPeer {
    MacAddress mac;
    MacAddress owner;
    uint32_t boot = 0;
    uint32_t group = 0;
    uint32_t lastSeenMs = 0;
    Role role = Role::Free;
    bool active = false;
};

struct GroupMember {
    MacAddress mac;
    uint32_t boot = 0;
    bool used = false;
    bool paired = false;
};

struct CommandTarget {
    MacAddress mac;
    uint32_t boot = 0;
    Confirmation confirmation = Confirmation::Pending;
    Result result = Result::Ok;
};

struct GroupOperation {
    uint32_t requestId = 0;
    uint32_t sequence = 0;
    uint32_t group = 0;
    uint32_t startedMs = 0;
    uint32_t lastSendMs = 0;
    Action action = Action::Create;
    Result result = Result::Ok;
    CommandTarget targets[5]{};
    size_t count = 0;
    bool running = false;
};

class GroupController {
public:
    static constexpr size_t maxPeers = 16;
    static constexpr size_t maxMembers = 5;
    static constexpr uint32_t peerExpiryMs = 10000;
    static constexpr uint32_t leaseMs = 120000;

    void begin(const MacAddress& self, uint32_t boot, GroupTransport& transport);
    void update(uint32_t nowMs);
    void receive(const MacAddress& source, const GroupMessage& message, uint32_t nowMs);
    void observeLegacy(const MacAddress& source, uint32_t nowMs);
    void execute(Action action, const MacAddress& target, uint32_t requestId, uint32_t nowMs);
    bool ledOverride(uint32_t nowMs, uint8_t& red, uint8_t& green) const;
    bool memberReachable(const GroupMember& member, uint32_t nowMs) const;

    Role role() const { return role_; }
    const MacAddress& self() const { return self_; }
    const MacAddress& owner() const { return owner_; }
    uint32_t group() const { return group_; }
    uint32_t boot() const { return boot_; }
    const GroupPeer* peers() const { return peers_; }
    const GroupMember* members() const { return members_; }
    const GroupOperation& operation() const { return operation_; }
    bool greenOn() const { return output_ == Output::Green; }

private:
    enum class Output : uint8_t { Waiting, Off, Green };
    struct Receipt {
        MacAddress mac;
        uint32_t boot = 0;
        uint32_t sequence = 0;
        Result result = Result::Ok;
        bool used = false;
    };

    GroupPeer* findPeer(const MacAddress& mac);
    GroupMember* findMember(const MacAddress& mac);
    GroupPeer* observe(const MacAddress& mac, uint32_t nowMs);
    void transmit(const MacAddress& target, GroupMessage message);
    void sendOperation(uint32_t nowMs);
    void finishOperation();
    void applyAck(size_t index, Result result);
    Result applyRequest(const MacAddress& source, const GroupMessage& message, uint32_t nowMs);
    void resetMembership();
    uint32_t nextSequence();

    GroupTransport* transport_ = nullptr;
    MacAddress self_;
    MacAddress owner_;
    uint32_t boot_ = 0;
    uint32_t group_ = 0;
    uint32_t leaderBoot_ = 0;
    uint32_t sequence_ = 0;
    uint32_t lastAnnouncementMs_ = 0;
    uint32_t lastLeaderMs_ = 0;
    uint32_t identifyStartedMs_ = 0;
    bool identifying_ = false;
    Role role_ = Role::Free;
    Output output_ = Output::Waiting;
    GroupPeer peers_[maxPeers]{};
    GroupMember members_[maxMembers - 1]{};
    Receipt receipts_[maxPeers]{};
    GroupOperation operation_;
};

const char* roleName(Role role);
const char* resultName(Result result);
const char* actionName(Action action);
const char* confirmationName(Confirmation confirmation);

} // namespace prestatir
