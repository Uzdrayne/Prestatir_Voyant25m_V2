#include "GroupController.h"

#include <string.h>

namespace prestatir {
namespace {
const uint8_t magic[] = {'P', 'V', '2', 'G'};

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
    data[4] = message.protocolVersion;
    data[5] = static_cast<uint8_t>(message.type);
    data[6] = message.value;
    data[7] = 0;
    write32(data + 8, message.boot);
    write32(data + 12, message.targetBoot);
    write32(data + 16, message.group);
    write32(data + 20, message.sequence);
    memcpy(data + 24, message.owner.bytes, 6);
    memset(data + 30, 0, 17);
    if (message.type == MessageType::Announcement && message.protocolVersion >= 7) {
        data[30] = static_cast<uint8_t>(message.battery.state);
        data[31] = static_cast<uint8_t>(message.battery.millivolts);
        data[32] = static_cast<uint8_t>(message.battery.millivolts >> 8);
        data[33] = message.battery.percent;
        if (message.protocolVersion >= 9) {
            data[34] = message.nameIndex;
            data[35] = message.nameCount;
            data[36] = message.nameChecksum;
            memcpy(data + 37, message.nameData, nameChunkBytes);
        }
    } else if (message.type == MessageType::SeriesPrepare) {
        write32(data + 30, message.sessionId);
        write32(data + 34, message.seriesConfig.reloadMs);
        write32(data + 38, message.seriesConfig.redMs);
        write32(data + 42, message.seriesConfig.greenMs);
        data[46] = message.seriesConfig.repetitions;
    } else if (message.type == MessageType::SeriesCancel) {
        write32(data + 30, message.sessionId);
    } else if (message.type == MessageType::SeriesStart) {
        write32(data + 30, message.sessionId);
        write32(data + 34, message.startAtMs);
    } else if (message.type == MessageType::SeriesSkipReload
               || message.type == MessageType::SeriesStop) {
        write32(data + 30, message.sessionId);
        write32(data + 34, message.startAtMs);
    } else if (message.type == MessageType::SeriesAbort) {
        write32(data + 30, message.sessionId);
    } else if (message.type == MessageType::ClockSyncRequest) {
        write32(data + 30, message.clockT1Ms);
    } else if (message.type == MessageType::ClockSyncReply) {
        write32(data + 30, message.clockT1Ms);
        write32(data + 34, message.clockT2Ms);
        write32(data + 38, message.clockT3Ms);
    }
    data[47] = data[48] = data[49] = 0;
    if (message.type == MessageType::SeriesPrepare && message.protocolVersion >= 8) {
        data[47] = message.redPercent;
        data[48] = message.greenPercent;
    }
}

bool decodeGroupMessage(const uint8_t* data, size_t size, GroupMessage& message) {
    const bool brightnessCarrier = size == groupPacketSize && data[4] == groupProtocolVersion
        && data[5] == static_cast<uint8_t>(MessageType::SeriesPrepare);
    if (size != groupPacketSize || memcmp(data, magic, sizeof(magic)) != 0
        || (data[4] != 3 && data[4] != 4 && data[4] != 5 && data[4] != 6 && data[4] != 7
            && data[4] != 8 && data[4] != groupProtocolVersion)
        || data[5] > static_cast<uint8_t>(data[4] == 3
            ? MessageType::ClockSyncReply
            : data[4] == 4 ? MessageType::SeriesStart
            : data[4] == 5 ? MessageType::SeriesStop : MessageType::SeriesAbort)
        || data[7] != 0
        || (!brightnessCarrier && (data[47] != 0 || data[48] != 0))
        || data[49] != 0) {
        return false;
    }
    message = GroupMessage{};
    message.protocolVersion = data[4];
    message.type = static_cast<MessageType>(data[5]);
    message.value = data[6];
    message.boot = read32(data + 8);
    message.targetBoot = read32(data + 12);
    message.group = read32(data + 16);
    message.sequence = read32(data + 20);
    memcpy(message.owner.bytes, data + 24, 6);
    if (message.type == MessageType::Announcement && message.protocolVersion >= 7) {
        message.battery.state = static_cast<BatteryState>(data[30]);
        message.battery.millivolts = static_cast<uint16_t>(data[31] | (data[32] << 8));
        message.battery.percent = data[33];
        if (message.protocolVersion == groupProtocolVersion) {
            message.nameIndex = data[34];
            message.nameCount = data[35];
            message.nameChecksum = data[36];
            memcpy(message.nameData, data + 37, nameChunkBytes);
            bool padded = true;  // après le premier octet nul, le morceau ne contient que des zéros
            bool ended = false;
            for (size_t i = 0; i < nameChunkBytes; ++i) {
                if (ended && message.nameData[i] != 0) padded = false;
                if (message.nameData[i] == 0) ended = true;
            }
            const bool nameValid = message.nameCount <= maxNameChunks && padded
                && (message.nameCount == 0
                    ? message.nameIndex == 0 && message.nameChecksum == 0 && message.nameData[0] == 0
                    : message.nameIndex < message.nameCount);
            return message.boot != 0 && message.value <= static_cast<uint8_t>(Role::Follower)
                && validBatteryStatus(message.battery) && nameValid;
        }
        return message.boot != 0 && message.value <= static_cast<uint8_t>(Role::Follower)
            && validBatteryStatus(message.battery) && data[34] == 0 && data[35] == 0
            && read32(data + 36) == 0 && read32(data + 40) == 0
            && data[44] == 0 && data[45] == 0 && data[46] == 0;
    }
    if (message.type == MessageType::SeriesPrepare) {
        message.sessionId = read32(data + 30);
        message.seriesConfig.reloadMs = read32(data + 34);
        message.seriesConfig.redMs = read32(data + 38);
        message.seriesConfig.greenMs = read32(data + 42);
        message.seriesConfig.repetitions = data[46];
        if (brightnessCarrier) {
            message.redPercent = data[47];
            message.greenPercent = data[48];
            if (!validBrightnessPercent(message.redPercent) || !validBrightnessPercent(message.greenPercent)) {
                return false;
            }
        }
        return message.boot != 0 && message.value == 0 && message.sessionId != 0
            && message.sequence != 0 && message.group != 0;
    }
    if (message.type == MessageType::SeriesCancel) {
        message.sessionId = read32(data + 30);
        return message.boot != 0 && message.value == 0 && message.sessionId != 0
            && message.sequence != 0 && message.group != 0
            && read32(data + 34) == 0 && read32(data + 38) == 0
            && read32(data + 42) == 0 && data[46] == 0;
    }
    if (message.type == MessageType::SeriesStart) {
        message.sessionId = read32(data + 30);
        message.startAtMs = read32(data + 34);
        return message.protocolVersion == groupProtocolVersion
            && message.boot != 0 && message.value == 0 && message.sessionId != 0
            && message.sequence != 0 && message.group != 0
            && read32(data + 38) == 0 && read32(data + 42) == 0 && data[46] == 0;
    }
    if (message.type == MessageType::SeriesSkipReload || message.type == MessageType::SeriesStop
        || message.type == MessageType::SeriesAbort) {
        message.sessionId = read32(data + 30);
        message.startAtMs = read32(data + 34);
        return message.protocolVersion == groupProtocolVersion && message.boot != 0
            && message.value == 0 && message.sessionId != 0 && message.sequence != 0
            && message.group != 0
            && (message.type != MessageType::SeriesAbort || message.startAtMs == 0)
            && read32(data + 38) == 0
            && read32(data + 42) == 0 && data[46] == 0;
    }
    if (message.type == MessageType::ClockSyncRequest) {
        message.clockT1Ms = read32(data + 30);
        return message.boot != 0 && message.value == 0
            && message.sequence != 0 && message.group != 0
            && message.sessionId == 0 && read32(data + 34) == 0
            && read32(data + 38) == 0 && read32(data + 42) == 0 && data[46] == 0;
    }
    if (message.type == MessageType::ClockSyncReply) {
        message.clockT1Ms = read32(data + 30);
        message.clockT2Ms = read32(data + 34);
        message.clockT3Ms = read32(data + 38);
        return message.boot != 0 && message.sequence != 0 && message.group != 0
            && message.sessionId == 0 && read32(data + 42) == 0 && data[46] == 0
            && message.value <= static_cast<uint8_t>(Result::Timeout);
    }
    return message.boot != 0 && message.sessionId == 0
        && read32(data + 30) == 0 && read32(data + 34) == 0
        && read32(data + 38) == 0 && read32(data + 42) == 0 && data[46] == 0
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
        case Action::SeriesPrepare: return "series-prepare";
        case Action::SeriesCancel: return "series-cancel";
        case Action::SeriesStart: return "series-start";
        case Action::SeriesSkipReload: return "series-skip-reload";
        case Action::SeriesStop: return "series-stop";
        case Action::SeriesRecover: return "series-recover";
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
