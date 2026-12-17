#include "VoyantProtocol.h"

namespace prestatir {
namespace {
using network::GroupKind;

struct Route {
    MessageType type;
    GroupKind kind;
    const char* action;
};

constexpr Route routes[] = {
    {MessageType::Announcement, GroupKind::Announcement, nullptr},
    {MessageType::Pair, GroupKind::Pair, nullptr},
    {MessageType::Release, GroupKind::Release, nullptr},
    {MessageType::Ack, GroupKind::Ack, nullptr},
    {MessageType::ClockRequest, GroupKind::ClockRequest, nullptr},
    {MessageType::ClockReply, GroupKind::ClockReply, nullptr},
    {MessageType::Identify, GroupKind::Command, "light.identify"},
    {MessageType::GreenOn, GroupKind::Command, "light.greenOn"},
    {MessageType::GreenOff, GroupKind::Command, "light.greenOff"},
    {MessageType::SeriesPrepare, GroupKind::Command, "series.prepare"},
    {MessageType::SeriesCancel, GroupKind::Command, "series.cancel"},
    {MessageType::SeriesStart, GroupKind::Command, "series.start"},
    {MessageType::SeriesSkipReload, GroupKind::Command, "series.skipReload"},
    {MessageType::SeriesStop, GroupKind::Command, "series.stop"},
    {MessageType::SeriesAbort, GroupKind::Command, "series.abort"}
};

bool scheduled(MessageType type) {
    return type == MessageType::SeriesStart || type == MessageType::SeriesSkipReload
        || type == MessageType::SeriesStop;
}

bool needsSession(MessageType type) {
    return scheduled(type) || type == MessageType::SeriesPrepare
        || type == MessageType::SeriesCancel || type == MessageType::SeriesAbort;
}

bool validCommand(const VoyantMessage& m) {
    return (m.group || m.type == MessageType::Identify)
        && (!needsSession(m.type) || m.sessionId)
        && (m.type != MessageType::SeriesPrepare
            || (validBrightnessPercent(m.redPercent) && validBrightnessPercent(m.greenPercent)));
}

bool readCommand(JsonObjectConst p, VoyantMessage& m) {
    if (!needsSession(m.type)) return p.size() == 0;
    if (!p["session"].is<uint32_t>()) return false;
    m.sessionId = p["session"].as<uint32_t>();
    if (scheduled(m.type)) {
        if (p.size() != 2 || !p["startAtMs"].is<uint32_t>()) return false;
        m.startAtMs = p["startAtMs"].as<uint32_t>();
    } else if (m.type == MessageType::SeriesPrepare) {
        if (p.size() != 7 || !p["reloadMs"].is<uint32_t>() || !p["redMs"].is<uint32_t>()
            || !p["greenMs"].is<uint32_t>() || !p["repetitions"].is<uint8_t>()
            || !p["redPercent"].is<uint8_t>() || !p["greenPercent"].is<uint8_t>()) return false;
        m.seriesConfig = {p["reloadMs"].as<uint32_t>(), p["redMs"].as<uint32_t>(),
                          p["greenMs"].as<uint32_t>(), p["repetitions"].as<uint8_t>()};
        m.redPercent = p["redPercent"].as<uint8_t>();
        m.greenPercent = p["greenPercent"].as<uint8_t>();
    } else if (p.size() != 1) return false;
    return true;
}
}

network::Result VoyantGroupCodec::encode(const Message& m, uint8_t (&data)[network::packetLimit], size_t& length) {
    length = 0;
    for (const auto& route : routes) {
        if (m.type != route.type) continue;
        JsonDocument doc;
        if (route.kind == GroupKind::Command) {
            if (!validCommand(m)) return network::Result::Invalid;
            doc["action"] = route.action;
            auto p = doc["params"].to<JsonObject>();
            if (needsSession(m.type)) p["session"] = m.sessionId;
            if (scheduled(m.type)) p["startAtMs"] = m.startAtMs;
            if (m.type == MessageType::SeriesPrepare) {
                p["reloadMs"] = m.seriesConfig.reloadMs;
                p["redMs"] = m.seriesConfig.redMs;
                p["greenMs"] = m.seriesConfig.greenMs;
                p["repetitions"] = m.seriesConfig.repetitions;
                p["redPercent"] = m.redPercent;
                p["greenPercent"] = m.greenPercent;
            }
        }
        return network::encodeGroupPacket(product, route.kind, m, doc, data, length);
    }
    return network::Result::Unknown;
}

bool VoyantGroupCodec::decode(const uint8_t* data, size_t size, Message& message) {
    JsonDocument doc;
    VoyantMessage decoded;
    GroupKind kind;
    if (network::decodeGroupPacket(product, data, size, kind, decoded, doc) != network::Result::Ok)
        return false;
    for (const auto& route : routes) {
        if (kind != route.kind || (route.action && doc["action"] != route.action)) continue;
        decoded.type = route.type;
        if (kind == GroupKind::Command
            && (!readCommand(doc["params"].as<JsonObjectConst>(), decoded) || !validCommand(decoded))) return false;
        message = decoded;
        return true;
    }
    return false;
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

} // namespace prestatir
