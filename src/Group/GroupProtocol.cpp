#include "GroupController.h"

#include <string.h>

namespace prestatir {
namespace {
const uint8_t magic[] = {'P', 'V', '2', 'G', 2};

void write32(uint8_t* data, uint32_t value) {
    for (size_t i = 0; i < 4; ++i) {
        data[i] = static_cast<uint8_t>(value >> (i * 8));
    }
}

uint32_t read32(const uint8_t* data) {
    uint32_t value = 0;
    for (size_t i = 0; i < 4; ++i) {
        value |= static_cast<uint32_t>(data[i]) << (i * 8);
    }
    return value;
}
}

bool MacAddress::operator==(const MacAddress& other) const {
    return memcmp(bytes, other.bytes, sizeof(bytes)) == 0;
}

void encodeGroupMessage(const GroupMessage& message, uint8_t* data) {
    memcpy(data, magic, sizeof(magic));
    data[5] = static_cast<uint8_t>(message.type);
    data[6] = message.value;
    data[7] = 0;
    write32(data + 8, message.boot);
    write32(data + 12, message.targetBoot);
    write32(data + 16, message.group);
    write32(data + 20, message.sequence);
    memcpy(data + 24, message.owner.bytes, 6);
}

bool decodeGroupMessage(const uint8_t* data, size_t size, GroupMessage& message) {
    if (size != groupPacketSize || memcmp(data, magic, sizeof(magic)) != 0
        || data[5] > static_cast<uint8_t>(MessageType::Ack) || data[7] != 0) {
        return false;
    }
    message.type = static_cast<MessageType>(data[5]);
    message.value = data[6];
    message.boot = read32(data + 8);
    message.targetBoot = read32(data + 12);
    message.group = read32(data + 16);
    message.sequence = read32(data + 20);
    memcpy(message.owner.bytes, data + 24, 6);
    return message.boot != 0
        && (message.type != MessageType::Announcement || message.value <= static_cast<uint8_t>(Role::Follower))
        && (message.type != MessageType::Ack || message.value <= static_cast<uint8_t>(Result::Timeout));
}

const char* roleName(Role role) {
    switch (role) {
        case Role::Free: return "free";
        case Role::Leader: return "leader";
        case Role::Follower: return "follower";
    }
    return "invalid";
}

const char* resultName(Result result) {
    switch (result) {
        case Result::Ok: return "ok";
        case Result::Busy: return "busy";
        case Result::NotMember: return "not-member";
        case Result::Unavailable: return "unavailable";
        case Result::Full: return "full";
        case Result::Stale: return "stale";
        case Result::Invalid: return "invalid";
        case Result::Timeout: return "timeout";
    }
    return "invalid";
}

const char* actionName(Action action) {
    switch (action) {
        case Action::Create: return "create";
        case Action::Pair: return "pair";
        case Action::Unpair: return "unpair";
        case Action::Identify: return "identify";
        case Action::GreenOn: return "green-on";
        case Action::GreenOff: return "green-off";
        case Action::Dissolve: return "dissolve";
    }
    return "invalid";
}

const char* confirmationName(Confirmation confirmation) {
    switch (confirmation) {
        case Confirmation::Pending: return "pending";
        case Confirmation::Confirmed: return "confirmed";
        case Confirmation::Rejected: return "rejected";
        case Confirmation::Unconfirmed: return "unconfirmed";
    }
    return "invalid";
}

} // namespace prestatir
