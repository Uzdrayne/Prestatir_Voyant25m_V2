#include "VoyantWeb.h"
#include "../Game/Disciplines.h"

#include <ArduinoJson.h>
#include <string.h>

namespace prestatir {
namespace {
bool readSeriesConfig(JsonVariantConst value, SeriesConfig& config) {
    if (!value.is<JsonObjectConst>()) return false;
    const JsonObjectConst object = value.as<JsonObjectConst>();
    if (!object["reloadMs"].is<uint32_t>() || !object["redMs"].is<uint32_t>()
        || !object["greenMs"].is<uint32_t>() || !object["repetitions"].is<uint32_t>()) {
        return false;
    }
    const uint32_t repetitions = object["repetitions"].as<uint32_t>();
    if (repetitions > UINT8_MAX) return false;
    config = {object["reloadMs"].as<uint32_t>(), object["redMs"].as<uint32_t>(),
              object["greenMs"].as<uint32_t>(), static_cast<uint8_t>(repetitions)};
    return true;
}
}

network::DeviceInfo VoyantWeb::identity(const Snapshot& state) const {
    return {state.self, state.boot, "Voyant 25 m", OtaUpdate::version(), state.settings.values.name};
}

void VoyantWeb::registerRoutes(AsyncWebServer& server, const network::DeviceInfo& device) {
    char mac[18];
    device.mac.format(mac);
    ota_.begin(server, mac, device.bootId);
    server.on("/api/disciplines", HTTP_GET, [this](AsyncWebServerRequest* request) {
        sendDisciplines(request);
    });
}

#ifdef PRESTATIR_TIMING_DIAGNOSTICS
void VoyantWeb::appendDiagnostics(String& frame, const VoyantOperation& operation) {
    const auto& probes = operation.probes;
    frame += ",\"blockedPolls\":" + String(probes.blocked)
        + ",\"probeTimeouts\":" + String(probes.timeouts)
        + ",\"probeSendFailures\":" + String(probes.sendFailures);
}
#endif

bool VoyantWeb::handleExtension(Session& session, const char* type, JsonDocument& document) {
    if (ota_.active()) {
        if (strcmp(type, "settings") == 0) {
            SettingsRequest denied;
            denied.client = session.client;
            denied.sequence = document["seq"] | 0U;
            if (denied.sequence) sendSettingsResult(denied, "busy");
            else sendError(session.client, "busy");
        } else {
            sendError(session.client, "busy", document["seq"] | 0U);
        }
        return true;
    }
    if (strcmp(type, "settings") == 0) {
        handleSettings(session, document);
        return true;
    }
    return false;
}

const char* VoyantWeb::readCommand(const JsonDocument& document, Command& command) {
    const char* name = document["action"] | "";
    bool known = false;
    for (Action action : {Action::Identify, Action::GreenOn, Action::GreenOff,
                          Action::SeriesPrepare, Action::SeriesCancel, Action::SeriesStart,
                          Action::SeriesSkipReload, Action::SeriesStop, Action::SeriesRecover}) {
        if (strcmp(name, actionName(action)) == 0) {
            command.action = action;
            known = true;
            break;
        }
    }
    if (!known || (command.action == Action::Identify
        && !MacAddress::parse(document["mac"] | static_cast<const char*>(nullptr), command.target))
        || (command.action == Action::SeriesPrepare
            && !readSeriesConfig(document["config"], command.seriesConfig))) {
        return "invalid-command";
    }
    return nullptr;
}

bool VoyantWeb::takeSettings(SettingsRequest& request) {
    if (!settingsPending_) return false;
    request = pendingSettings_;
    settingsPending_ = false;
    return true;
}

void VoyantWeb::sendSettingsResult(const SettingsRequest& request, const char* error) {
    sendFrame(request.client, "{\"v\":1,\"type\":\"settings-result\",\"bootId\":" + String(currentState().boot)
        + ",\"seq\":" + String(request.sequence) + ",\"error\":\"" + error + "\"}");
}

void VoyantWeb::handleSettings(Session& session, JsonDocument& document) {
    const char* mode = document["mode"] | "";
    SettingsRequest request;
    request.client = session.client;
    if (strcmp(mode, "save") == 0) {
        if (!document["seq"].is<uint32_t>() || !document["seq"].as<uint32_t>()) {
            sendError(session.client, "invalid-settings");
            return;
        }
        request.sequence = document["seq"].as<uint32_t>();
    }
    const auto reject = [&](const char* error) {
        if (request.sequence) sendSettingsResult(request, error);
        else sendError(session.client, error);
    };
    const auto& state = currentState();
    if (!document["bootId"].is<uint32_t>() || document["bootId"].as<uint32_t>() != state.boot) {
        reject("restarted");
        return;
    }
    session.lastHeardMs = millis();
    if (strcmp(mode, "preview-end") == 0) {
        request.mode = SettingsRequest::Mode::PreviewEnd;
    } else if (strcmp(mode, "preview") == 0 || strcmp(mode, "save") == 0) {
        request.mode = mode[0] == 'p' ? SettingsRequest::Mode::Preview : SettingsRequest::Mode::Save;
        if (!document["red"].is<uint32_t>() || !document["green"].is<uint32_t>()
            || !validBrightnessPercent(document["red"].as<uint32_t>())
            || !validBrightnessPercent(document["green"].as<uint32_t>())) {
            reject("invalid-settings");
            return;
        }
        request.settings.redPercent = static_cast<uint8_t>(document["red"].as<uint32_t>());
        request.settings.greenPercent = static_cast<uint8_t>(document["green"].as<uint32_t>());
        if (request.mode == SettingsRequest::Mode::Preview) {
            // L'aperçu allume les couleurs cochées sur la page, à la luminosité de leur curseur.
            if (!document["litRed"].is<bool>() || !document["litGreen"].is<bool>()) {
                sendError(session.client, "invalid-settings");
                return;
            }
            request.previewRed = document["litRed"].as<bool>();
            request.previewGreen = document["litGreen"].as<bool>();
        }
        if (request.mode == SettingsRequest::Mode::Save) {
            if (!document["revision"].is<uint32_t>() || document["revision"].as<uint32_t>() != state.settings.revision) {
                reject("stale");
                return;
            }
            if (settingsPending_ && pendingSettings_.mode == SettingsRequest::Mode::Save) {
                reject("busy");
                return;
            }
            const JsonString name = document["name"].as<JsonString>();
            if (!name.c_str() || (name.size() && !validDeviceName(name.c_str(), name.size()))) {
                reject("invalid-settings");
                return;
            }
            memcpy(request.settings.name, name.c_str(), name.size() + 1);
        }
    } else {
        sendError(session.client, "invalid-settings");
        return;
    }
    if (request.mode != SettingsRequest::Mode::PreviewEnd && !allowsSettings(state.series.state)) {
        reject("series-active");
        return;
    }
    // Un enregistrement en attente ne doit pas être écrasé par un aperçu plus récent.
    if (!settingsPending_ || pendingSettings_.mode != SettingsRequest::Mode::Save) {
        pendingSettings_ = request;
        settingsPending_ = true;
    }
}

bool VoyantWeb::changed(const Snapshot& a, const Snapshot& b) const {
    if (a.green != b.green || a.busy != b.busy
        || a.series.changed(b.series)
        || a.seriesPreparedConfirmed != b.seriesPreparedConfirmed
        || a.seriesUncertain != b.seriesUncertain
        || a.seriesRecoveryAvailable != b.seriesRecoveryAvailable || a.battery != b.battery
        || a.settings.revision != b.settings.revision) return true;
    const auto& x = a.operation;
    const auto& y = b.operation;
    if (x.requestId != y.requestId || x.action != y.action || x.result != y.result
        || x.running != y.running || x.scheduled != y.scheduled
        || x.recoveryPairing != y.recoveryPairing
        || x.sessionId != y.sessionId || x.startAtMs != y.startAtMs
        || x.rollbackAttempted != y.rollbackAttempted
        || x.rollingBack != y.rollingBack || x.rollbackComplete != y.rollbackComplete) return true;
    return network::WebJson::targetsChanged(x, y);
}

void VoyantWeb::publish(const VoyantController& group, const network::Discovery& discovery,
                        const SettingsState& settings, uint32_t nowMs) {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    const uint32_t startedUs = micros();
#endif
    Snapshot next;
    if (!next.capture(group, discovery, nowMs)) Serial.println("WARN: invalid peer name omitted");
    next.battery = group.batteryStatus();
    next.settings = settings;
    next.green = group.greenOn();
    next.operation = group.operation();
    next.series = group.seriesSession().status(nowMs);
    next.seriesPreparedConfirmed = group.seriesPreparedConfirmed();
    next.seriesUncertain = group.seriesUncertain();
    next.seriesRecoveryAvailable = group.seriesRecoveryAvailable(nowMs);
    next.health = discovery.health();
    const auto* completed = next.operation.running ? nullptr : complete(next.operation.requestId, next.operation);
    next.busy = commandInFlight();
    publishState(next, discovery.neighbors(), nowMs, next.series.active(), completed);
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    publishUs_ += micros() - startedUs;
#endif
}

void VoyantWeb::appendFields(String& json, const Snapshot& snapshot) {
    json += ",\"green\":";
    json += snapshot.green ? "true" : "false";
    json += ",\"busy\":";
    json += snapshot.busy ? "true" : "false";
    json += ",\"battery\":";
    network::WebPortal::appendBattery(json, snapshot.battery, 0);
    json += ",\"settings\":{\"name\":\"";
    const auto& settings = snapshot.settings;
    network::WebPortal::appendDeviceName(json, settings.values.name);
    json += "\",\"redPercent\":" + String(settings.values.redPercent)
        + ",\"greenPercent\":" + String(settings.values.greenPercent)
        + ",\"revision\":" + String(settings.revision)
        + ",\"saveFailed\":" + String(settings.saveFailed ? "true" : "false")
        + ",\"firmware\":\"v" + OtaUpdate::version() + " \\u00b7 PNX v" + String(network::packetVersion) + "\"}";
    const auto& series = snapshot.series;
    json += ",\"series\":{\"sessionId\":";
    json += String(series.sessionId);
    json += ",\"state\":\"";
    json += seriesSessionStateName(series.state);
    json += "\",\"phase\":\"";
    json += seriesEngineStateName(series.phase);
    json += "\",\"remainingMs\":";
    json += String(series.remainingMs);
    json += ",\"reloadMs\":";
    json += String(series.config.reloadMs);
    json += ",\"redMs\":";
    json += String(series.config.redMs);
    json += ",\"greenMs\":";
    json += String(series.config.greenMs);
    json += ",\"repetitions\":";
    json += String(static_cast<unsigned int>(series.config.repetitions));
    json += ",\"repetition\":";
    json += String(static_cast<unsigned int>(series.repetition));
    json += ",\"startAtMs\":";
    json += String(series.startAtMs);
    json += ",\"preparedConfirmed\":";
    json += snapshot.seriesPreparedConfirmed ? "true" : "false";
    json += ",\"uncertain\":";
    json += snapshot.seriesUncertain ? "true" : "false";
    json += ",\"recoveryAvailable\":";
    json += snapshot.seriesRecoveryAvailable ? "true" : "false";
    json += "},\"capabilities\":[\"Groupe\",\"Séries synchronisées\",\"Réglages\",\"OTA\"],\"otaReturn\":\"/settings.html\"";
    json += ",\"operation\":";
    appendOperation(json, snapshot.operation);
}

void VoyantWeb::appendOperation(String& json, const VoyantOperation& operation) {
    json += "{\"requestId\":";
    json += String(operation.requestId);
    json += ",\"action\":\"";
    json += actionName(operation.action);
    json += "\",\"sessionId\":";
    json += String(operation.sessionId);
    json += ",\"startAtMs\":";
    json += String(operation.startAtMs);
    json += ",\"running\":";
    json += operation.running ? "true" : "false";
    json += ",\"scheduled\":";
    json += operation.scheduled ? "true" : "false";
    json += ",\"recoveryPairing\":";
    json += operation.recoveryPairing ? "true" : "false";
    json += ",\"rollbackAttempted\":";
    json += operation.rollbackAttempted ? "true" : "false";
    json += ",\"rollingBack\":";
    json += operation.rollingBack ? "true" : "false";
    json += ",\"rollbackComplete\":";
    json += operation.rollbackComplete ? "true" : "false";
    json += ",\"result\":\"";
    json += resultName(operation.result);
    json += '"';
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    if (operation.refusal) {
        const auto& stats = operation.clockDiagnostics;
        json += ",\"refusal\":{\"reason\":\"" + String(operation.refusal) + "\",\"member\":\"";
        network::WebJson::mac(json, operation.refusedMember);
        json += "\",\"usable\":" + String(stats.usable)
            + ",\"expired\":" + String(stats.expired)
            + ",\"slow\":" + String(stats.slow)
            + ",\"newestAgeMs\":" + (stats.newestAgeMs == UINT32_MAX ? String("null") : String(stats.newestAgeMs))
            + ",\"worstRecentRttMs\":" + String(stats.worstRecentRttMs)
            + ",\"uncertaintyMs\":" + (stats.usable < ClockSyncEstimator::minimumSamples
                ? String("null") : String(stats.uncertaintyMs)) + "}";
    }
#endif
    network::WebJson::appendTargets(json, operation, operation.rollbackAttempted);
    json += '}';
}

void VoyantWeb::sendDisciplines(AsyncWebServerRequest* request) {
    JsonDocument document;
    document["defaultReloadMs"] = defaultReloadMs;
    JsonArray presets = document["presets"].to<JsonArray>();
    for (size_t i = 0; i < presetDisciplineCount; ++i) {
        const auto* discipline = presetDiscipline(i);
        JsonObject preset = presets.add<JsonObject>();
        preset["id"] = static_cast<uint8_t>(discipline->id);
        preset["name"] = discipline->name;
        preset["redMs"] = discipline->redMs;
        preset["greenMs"] = discipline->greenMs;
        preset["repetitions"] = discipline->repetitions;
    }
    String body;
    serializeJson(document, body);
    network::WebPortal::sendJson(request, body);
}

} // namespace prestatir
