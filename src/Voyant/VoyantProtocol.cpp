#include "VoyantProtocol.h"
#include <Web/GroupActions.h>

namespace prestatir {

constexpr network::CommandRoute<VoyantCommand> VoyantProtocol::routes[];

namespace {
bool scheduled(VoyantCommand command) {
    const auto* route = VoyantGroupCodec::route(command);
    return route && route->phase == network::GroupPhase::Scheduled;
}

bool validBrightness(const VoyantMessage& message) {
    return validBrightnessPercent(message.redPercent) && validBrightnessPercent(message.greenPercent);
}
}

bool VoyantProtocol::needsSession(VoyantCommand command) {
    return scheduled(command) || command == VoyantCommand::SeriesPrepare
        || command == VoyantCommand::SeriesCancel || command == VoyantCommand::SeriesAbort;
}

bool VoyantProtocol::writeParams(const Message& m, JsonObject p) {
    if (!needsSession(m.command)) return true;
    if (!m.sessionId) return false;
    p["session"] = m.sessionId;
    if (scheduled(m.command)) {
        p["startAtMs"] = m.startAtMs;
    } else if (m.command == VoyantCommand::SeriesPrepare) {
        if (!validBrightness(m)) return false;
        p["reloadMs"] = m.seriesConfig.reloadMs;
        p["redMs"] = m.seriesConfig.redMs;
        p["greenMs"] = m.seriesConfig.greenMs;
        p["repetitions"] = m.seriesConfig.repetitions;
        p["redPercent"] = m.redPercent;
        p["greenPercent"] = m.greenPercent;
    }
    return true;
}

bool VoyantProtocol::readParams(JsonObjectConst p, Message& m) {
    if (!needsSession(m.command)) return p.size() == 0;
    if (!p["session"].is<uint32_t>()) return false;
    m.sessionId = p["session"].as<uint32_t>();
    if (!m.sessionId) return false;
    if (scheduled(m.command)) {
        if (p.size() != 2 || !p["startAtMs"].is<uint32_t>()) return false;
        m.startAtMs = p["startAtMs"].as<uint32_t>();
    } else if (m.command == VoyantCommand::SeriesPrepare) {
        if (p.size() != 7 || !p["reloadMs"].is<uint32_t>() || !p["redMs"].is<uint32_t>()
            || !p["greenMs"].is<uint32_t>() || !p["repetitions"].is<uint8_t>()
            || !p["redPercent"].is<uint8_t>() || !p["greenPercent"].is<uint8_t>()) return false;
        m.seriesConfig = {p["reloadMs"].as<uint32_t>(), p["redMs"].as<uint32_t>(),
                          p["greenMs"].as<uint32_t>(), p["repetitions"].as<uint8_t>()};
        m.redPercent = p["redPercent"].as<uint8_t>();
        m.greenPercent = p["greenPercent"].as<uint8_t>();
        return validBrightness(m);
    } else if (p.size() != 1) return false;
    return true;
}

const char* actionName(Action action) {
    switch (action) {
        case Action::Identify: return "identify";
        case Action::GreenOn: return "green-on";
        case Action::GreenOff: return "green-off";
        case Action::Create:
        case Action::Pair:
        case Action::Unpair:
        case Action::Dissolve: return network::GroupActions<Action>::name(action);
        case Action::SeriesPrepare: return "series-prepare";
        case Action::SeriesCancel: return "series-cancel";
        case Action::SeriesStart: return "series-start";
        case Action::SeriesSkipReload: return "series-skip-reload";
        case Action::SeriesStop: return "series-stop";
        case Action::SeriesRecover: return "series-recover";
    }
    return "invalid";
}

} // namespace prestatir
