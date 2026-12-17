#include "DiagnosticServer.h"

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

void DiagnosticServer::update() {
    portal_.update();
    updateSocket();
}

#ifdef PRESTATIR_TIMING_DIAGNOSTICS
void DiagnosticServer::appendDiagnostics(String& frame, const VoyantOperation& operation) {
    const auto& probes = operation.probes;
    frame += ",\"blockedPolls\":" + String(probes.blocked)
        + ",\"probeTimeouts\":" + String(probes.timeouts)
        + ",\"probeSendFailures\":" + String(probes.sendFailures);
}
#endif

void DiagnosticServer::handleProductMessage(Session& session, const char* type, JsonDocument& document) {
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
        return;
    }
    if (strcmp(type, "settings") == 0) {
        handleSettings(session, document);
        return;
    }
    uint32_t sequence;
    if (!readCommandHeader(session, document, sequence)) return;
    Command command;
    const char* name = document["action"] | "";
    bool known = false;
    for (Action action : {Action::Create, Action::Pair, Action::Unpair, Action::Identify,
                          Action::GreenOn, Action::GreenOff, Action::Dissolve,
                          Action::SeriesPrepare, Action::SeriesCancel, Action::SeriesStart,
                          Action::SeriesSkipReload, Action::SeriesStop, Action::SeriesRecover}) {
        if (strcmp(name, actionName(action)) == 0) {
            command.action = action;
            known = true;
            break;
        }
    }
    if (!known || ((command.action == Action::Pair || command.action == Action::Unpair || command.action == Action::Identify)
        && !MacAddress::parse(document["mac"] | static_cast<const char*>(nullptr), command.target))
        || (command.action == Action::SeriesPrepare
            && !readSeriesConfig(document["config"], command.seriesConfig))) {
        sendError(session.client, "invalid-command", sequence);
        return;
    }
    submit(session, sequence, command, discoveryReady_);
}

void DiagnosticServer::setSettings(const DeviceSettings& settings, uint32_t revision, bool saveFailed) {
    settings_ = settings;
    settingsRevision_ = revision;
    settingsSaveFailed_ = saveFailed;
}

bool DiagnosticServer::takeSettings(SettingsRequest& request) {
    if (!settingsPending_) return false;
    request = pendingSettings_;
    settingsPending_ = false;
    return true;
}

void DiagnosticServer::sendSettingsResult(const SettingsRequest& request, const char* error) {
    sendFrame(request.client, "{\"v\":1,\"type\":\"settings-result\",\"bootId\":" + String(snapshot_.boot)
        + ",\"seq\":" + String(request.sequence) + ",\"error\":\"" + error + "\"}");
}

void DiagnosticServer::handleSettings(Session& session, JsonDocument& document) {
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
    if (!document["bootId"].is<uint32_t>() || document["bootId"].as<uint32_t>() != snapshot_.boot) {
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
            if (!document["revision"].is<uint32_t>() || document["revision"].as<uint32_t>() != settingsRevision_) {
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
    if (request.mode != SettingsRequest::Mode::PreviewEnd
        && (snapshot_.seriesState == SeriesSessionState::Prepared
            || snapshot_.seriesState == SeriesSessionState::Scheduled
            || snapshot_.seriesState == SeriesSessionState::Running)) {
        reject("series-active");
        return;
    }
    // Un enregistrement en attente ne doit pas être écrasé par un aperçu plus récent.
    if (!settingsPending_ || pendingSettings_.mode != SettingsRequest::Mode::Save) {
        pendingSettings_ = request;
        settingsPending_ = true;
    }
}

bool DiagnosticServer::changed(const Snapshot& a, const Snapshot& b) const {
    if (a.self != b.self || a.owner != b.owner || a.role != b.role || a.group != b.group
        || a.boot != b.boot || a.health.droppedEvents != b.health.droppedEvents
        || a.health.sendFailures != b.health.sendFailures || a.health.stale != b.health.stale
        || a.health.invalid != b.health.invalid || a.green != b.green || a.busy != b.busy
        || a.seriesSessionId != b.seriesSessionId || a.seriesStartAtMs != b.seriesStartAtMs
        || a.seriesState != b.seriesState || a.seriesPhase != b.seriesPhase
        || a.seriesConfig.reloadMs != b.seriesConfig.reloadMs
        || a.seriesConfig.redMs != b.seriesConfig.redMs
        || a.seriesConfig.greenMs != b.seriesConfig.greenMs
        || a.seriesConfig.repetitions != b.seriesConfig.repetitions
        || a.seriesRepetition != b.seriesRepetition
        || a.seriesPreparedConfirmed != b.seriesPreparedConfirmed
        || a.seriesUncertain != b.seriesUncertain
        || a.seriesRecoveryAvailable != b.seriesRecoveryAvailable || a.battery != b.battery
        || a.settingsRevision != b.settingsRevision || a.settingsSaveFailed != b.settingsSaveFailed
        || a.settings.redPercent != b.settings.redPercent || a.settings.greenPercent != b.settings.greenPercent
        || strcmp(a.settings.name, b.settings.name) != 0) return true;
    for (size_t i = 0; i < VoyantController::maxPeers; ++i) {
        const auto& x = a.devices[i];
        const auto& y = b.devices[i];
        if (x.active != y.active || x.mac != y.mac || x.boot != y.boot
            || x.protocolVersion != y.protocolVersion || x.compatible != y.compatible || x.role != y.role
            || x.owner != y.owner || x.group != y.group || x.battery != y.battery
            || strcmp(x.name, y.name) != 0
            || a.batteryFresh[i] != b.batteryFresh[i]) return true;
    }
    for (size_t i = 0; i < VoyantController::maxMembers - 1; ++i) {
        const auto& x = a.members[i];
        const auto& y = b.members[i];
        if (x.used != y.used || x.paired != y.paired || x.mac != y.mac || x.boot != y.boot
            || a.reachable[i] != b.reachable[i] || a.clockReady[i] != b.clockReady[i]) return true;
    }
    const auto& x = a.operation;
    const auto& y = b.operation;
    if (x.requestId != y.requestId || x.action != y.action || x.result != y.result
        || x.running != y.running || x.scheduled != y.scheduled || x.count != y.count
        || x.recoveryPairing != y.recoveryPairing
        || x.sessionId != y.sessionId || x.startAtMs != y.startAtMs
        || x.rollbackAttempted != y.rollbackAttempted
        || x.rollingBack != y.rollingBack || x.rollbackComplete != y.rollbackComplete) return true;
    for (size_t i = 0; i < x.count; ++i) {
        if (x.targets[i].mac != y.targets[i].mac || x.targets[i].confirmation != y.targets[i].confirmation
            || x.targets[i].result != y.targets[i].result
            || x.targets[i].rollbackRequired != y.targets[i].rollbackRequired
            || x.targets[i].rollbackConfirmation != y.targets[i].rollbackConfirmation
            || x.targets[i].rollbackResult != y.targets[i].rollbackResult) return true;
    }
    return false;
}

} // namespace prestatir
