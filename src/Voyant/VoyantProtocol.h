#pragma once

#include <Protocol/GroupCodec.h>
#include "../Game/SeriesEngine.h"
#include "../Hardware/HardwareSettings.h"

namespace prestatir {

// Numeric values are used only by the timing CSV. PNX transmits the action name.
enum class VoyantCommand : uint8_t {
    Identify = 3, GreenOn, GreenOff, SeriesPrepare = 7, SeriesCancel,
    SeriesStart = 11, SeriesSkipReload, SeriesStop, SeriesAbort
};
enum class Action : uint8_t {
    Create, Pair, Unpair, Identify, GreenOn, GreenOff, Dissolve, SeriesPrepare, SeriesCancel,
    SeriesStart, SeriesSkipReload, SeriesStop, SeriesRecover
};
using Result = network::GroupResult;

struct VoyantMessage : network::GroupMessage<VoyantCommand> {
    uint32_t sessionId = 0;
    SeriesConfig seriesConfig{0, 0, 0, 0};
    uint32_t startAtMs = 0;
    uint8_t redPercent = maxBrightnessPercent;
    uint8_t greenPercent = maxBrightnessPercent;
};

struct VoyantProtocol {
    using Message = VoyantMessage;
    static constexpr auto product = network::Product::Light;
    static constexpr network::CommandRoute<VoyantCommand> routes[] = {
        {VoyantCommand::Identify, "light.identify", network::GroupRequest::Standalone},
        {VoyantCommand::GreenOn, "light.greenOn", network::GroupRequest::Member},
        {VoyantCommand::GreenOff, "light.greenOff", network::GroupRequest::Member},
        {VoyantCommand::SeriesPrepare, "series.prepare", network::GroupRequest::MemberWithoutRenewal, network::GroupPhase::Prepare},
        {VoyantCommand::SeriesCancel, "series.cancel", network::GroupRequest::MemberWithoutRenewal},
        {VoyantCommand::SeriesStart, "series.start", network::GroupRequest::Member, network::GroupPhase::Scheduled},
        {VoyantCommand::SeriesSkipReload, "series.skipReload", network::GroupRequest::Member, network::GroupPhase::Scheduled},
        {VoyantCommand::SeriesStop, "series.stop", network::GroupRequest::Member, network::GroupPhase::Scheduled},
        {VoyantCommand::SeriesAbort, "series.abort", network::GroupRequest::Member}
    };
    static bool needsSession(VoyantCommand command);
    static bool writeParams(const Message& message, JsonObject params);
    static bool readParams(JsonObjectConst params, Message& message);
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    static network::GroupTrace trace(const Message& message) {
        return {static_cast<unsigned>(message.command), message.sessionId, message.startAtMs};
    }
#endif
};

using VoyantGroupCodec = network::GroupCodec<VoyantProtocol>;
const char* actionName(Action action);

} // namespace prestatir
