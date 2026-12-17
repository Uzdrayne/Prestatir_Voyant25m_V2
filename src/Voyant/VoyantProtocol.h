#pragma once

#include <Protocol/GroupPacket.h>
#include "../Game/SeriesEngine.h"
#include "../Hardware/HardwareSettings.h"

namespace prestatir {

enum class MessageType : uint8_t {
    Announcement, Pair, Release, Identify, GreenOn, GreenOff, Ack,
    SeriesPrepare, SeriesCancel, ClockRequest, ClockReply, SeriesStart,
    SeriesSkipReload, SeriesStop, SeriesAbort
};
enum class Action : uint8_t {
    Create, Pair, Unpair, Identify, GreenOn, GreenOff, Dissolve, SeriesPrepare, SeriesCancel,
    SeriesStart, SeriesSkipReload, SeriesStop, SeriesRecover
};
using Result = network::GroupResult;

struct VoyantMessage : network::GroupHeader {
    MessageType type = MessageType::Announcement;
    uint32_t sessionId = 0;
    SeriesConfig seriesConfig{0, 0, 0, 0};
    uint32_t startAtMs = 0;
    uint8_t redPercent = maxBrightnessPercent;
    uint8_t greenPercent = maxBrightnessPercent;
};

struct VoyantGroupCodec {
    using Message = VoyantMessage;
    static constexpr auto product = network::Product::Light;
    static network::Result encode(const Message& message, uint8_t (&data)[network::packetLimit], size_t& length);
    static bool decode(const uint8_t* data, size_t size, Message& message);
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    static network::GroupTrace trace(const Message& message) {
        return {static_cast<unsigned>(message.type), message.sessionId, message.startAtMs};
    }
#endif
};

const char* resultName(Result result);
const char* actionName(Action action);

} // namespace prestatir
