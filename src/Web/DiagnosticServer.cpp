#include "DiagnosticServer.h"

#include <ArduinoJson.h>
#include <string.h>

#include "../Game/Disciplines.h"

namespace prestatir {
namespace {
String macText(const MacAddress& mac) {
    char text[18];
    mac.format(text);
    return String(text);
}

}

bool DiagnosticServer::begin(const IPAddress& address, const char* ssid, bool discoveryReady) {
    ssid_ = ssid;
    discoveryReady_ = discoveryReady;
    if (!portal_.begin(server_, address)) return false;
    if (!beginSocket(server_, snapshot_.boot)) {
        portal_.stop();
        return false;
    }
    ota_.begin(server_, macText(snapshot_.self), snapshot_.boot);
    server_.on("/api/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        sendStatus(request);
    });
    server_.on("/api/disciplines", HTTP_GET, [this](AsyncWebServerRequest* request) {
        sendDisciplines(request);
    });
    server_.on("/api/action", HTTP_POST, [](AsyncWebServerRequest* request) {
        request->send(405, "application/json", "{\"error\":\"use-websocket\"}");
    });
    server_.begin();
    return true;
}

void DiagnosticServer::publish(const VoyantController& group, const network::Discovery& discovery, uint32_t nowMs) {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    const uint32_t startedUs = micros();
#endif
    Snapshot next;
    for (size_t i = 0; i < VoyantController::maxPeers; ++i) {
        auto& device = next.devices[i];
        static_cast<GroupPeer&>(device) = group.peers()[i];
        if (!device.active) continue;
        next.batteryFresh[i] = nowMs - device.lastSeenMs < 3000;
        if (device.compatible) strcpy(device.name, discovery.nameFor(device.mac, device.boot));
    }
    for (size_t i = 0; i < VoyantController::maxMembers - 1; ++i) {
        const auto& member = group.members()[i];
        if (!member.used) continue;
        next.members[i].used = true;
        next.members[i].mac = member.mac;
        next.members[i].boot = member.boot;
        next.members[i].paired = member.paired;
        next.reachable[i] = group.memberReachable(member, nowMs);
        ClockQuality quality{};
        next.clockReady[i] = group.clockQuality(member, nowMs, quality);
        if (next.clockReady[i]) {
            next.clockRttMs[i] = quality.roundTripMs;
            next.clockUncertaintyMs[i] = quality.uncertaintyMs;
        }
    }
    next.self = group.self();
    next.owner = group.owner();
    next.role = group.role();
    next.group = group.group();
    next.boot = group.boot();
    next.battery = group.batteryStatus();
    next.settings = settings_;
    next.settingsRevision = settingsRevision_;
    next.settingsSaveFailed = settingsSaveFailed_;
    next.green = group.greenOn();
    next.operation = group.operation();
    const auto& series = group.seriesSession();
    const auto& engine = series.engine();
    next.seriesSessionId = series.sessionId();
    next.seriesStartAtMs = series.localStartMs();
    next.seriesState = series.state();
    next.seriesPhase = engine.state();
    next.seriesConfig = engine.config();
    next.seriesRepetition = engine.repetition();
    next.seriesRemainingMs = engine.remainingMs(nowMs);
    next.seriesPreparedConfirmed = group.seriesPreparedConfirmed();
    next.seriesUncertain = group.seriesUncertain();
    next.seriesRecoveryAvailable = group.seriesRecoveryAvailable(nowMs);
    next.health = discovery.health();
    portal_.publishNeighbors(discovery.neighbors());
    const auto* completed = next.operation.running ? nullptr : complete(next.operation.requestId, next.operation);
    next.busy = commandInFlight();
    portENTER_CRITICAL(&snapshotLock_);
    snapshot_ = next;
    portEXIT_CRITICAL(&snapshotLock_);
    if (completed) notify(*completed);
    if (nowMs - lastCheckMs_ >= 50) {
        lastCheckMs_ = nowMs;
        const bool seriesActive = next.seriesState == SeriesSessionState::Scheduled
            || next.seriesState == SeriesSessionState::Running;
        if (changed(next, lastPublished_)
            || (seriesActive && nowMs - lastPushMs_ >= 500)
            || nowMs - lastPushMs_ >= 1000) {
            lastPublished_ = next;
            lastPushMs_ = nowMs;
            markStatePending();
        }
        flushStates();
    }
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    publishUs_ += micros() - startedUs;
#endif
}

void DiagnosticServer::appendStatus(String& json, const Snapshot& snapshot, bool includeNeighbors) {
    size_t capacity = json.length() + 1824;
    for (const auto& device : snapshot.devices) if (device.active) capacity += 200;
    for (const auto& member : snapshot.members) if (member.used) capacity += 256;
    if (!json.reserve(capacity)) Serial.println("WARN: status buffer preallocation failed");
    json += "{\"ap\":\"" + ssid_ + "\",\"discoveryReady\":";
    json += discoveryReady_ ? "true" : "false";
    json += ",\"groupConfig\":{\"enabled\":";
    json += VoyantGroupConfig::enabled ? "true" : "false";
    json += ",\"canCreateGroup\":";
    json += VoyantController::canCreate ? "true" : "false";
    json += ",\"canBeLeader\":";
    json += VoyantGroupConfig::enabled && VoyantGroupConfig::canBeLeader ? "true" : "false";
    json += ",\"canBeFollower\":";
    json += VoyantController::canFollow ? "true" : "false";
    json += ",\"synchronized\":";
    json += VoyantGroupConfig::enabled && VoyantGroupConfig::synchronized ? "true" : "false";
    json += ",\"maxDevices\":";
    json += String(VoyantController::maxMembers);
    json += ",\"maxPeers\":";
    json += String(VoyantController::maxPeers);
    json += '}';
    json += ",\"self\":\"" + macText(snapshot.self) + "\",\"role\":\"";
    json += roleName(snapshot.role);
    json += "\",\"owner\":\"" + macText(snapshot.owner) + "\",\"groupId\":";
    json += String(snapshot.group);
    json += ",\"bootId\":";
    json += String(snapshot.boot);
    const network::DeviceInfo identity{snapshot.self, snapshot.boot, "Voyant 25 m",
                                        OtaUpdate::version(), snapshot.settings.name};
    json += ",\"identity\":";
    const size_t identityStart = json.length();
    if (!identity.appendJson(json)) {
        Serial.println("ERROR: cannot serialize device identity");
        json.remove(identityStart);
        json += "null";
    }
    json += ",\"green\":";
    json += snapshot.green ? "true" : "false";
    json += ",\"busy\":";
    json += snapshot.busy ? "true" : "false";
    json += ",\"battery\":";
    appendBattery(json, snapshot.battery, 0);
    json += ",\"settings\":{\"name\":\"";
    network::WebPortal::appendDeviceName(json, snapshot.settings.name);
    json += "\",\"redPercent\":" + String(snapshot.settings.redPercent)
        + ",\"greenPercent\":" + String(snapshot.settings.greenPercent)
        + ",\"revision\":" + String(snapshot.settingsRevision)
        + ",\"saveFailed\":" + String(snapshot.settingsSaveFailed ? "true" : "false")
        + ",\"firmware\":\"v" + OtaUpdate::version() + " \\u00b7 PNX v" + String(network::packetVersion) + "\"}";
    json += ",\"series\":{\"sessionId\":";
    json += String(snapshot.seriesSessionId);
    json += ",\"state\":\"";
    json += seriesSessionStateName(snapshot.seriesState);
    json += "\",\"phase\":\"";
    json += seriesEngineStateName(snapshot.seriesPhase);
    json += "\",\"remainingMs\":";
    json += String(snapshot.seriesRemainingMs);
    json += ",\"reloadMs\":";
    json += String(snapshot.seriesConfig.reloadMs);
    json += ",\"redMs\":";
    json += String(snapshot.seriesConfig.redMs);
    json += ",\"greenMs\":";
    json += String(snapshot.seriesConfig.greenMs);
    json += ",\"repetitions\":";
    json += String(static_cast<unsigned int>(snapshot.seriesConfig.repetitions));
    json += ",\"repetition\":";
    json += String(static_cast<unsigned int>(snapshot.seriesRepetition));
    json += ",\"startAtMs\":";
    json += String(snapshot.seriesStartAtMs);
    json += ",\"preparedConfirmed\":";
    json += snapshot.seriesPreparedConfirmed ? "true" : "false";
    json += ",\"uncertain\":";
    json += snapshot.seriesUncertain ? "true" : "false";
    json += ",\"recoveryAvailable\":";
    json += snapshot.seriesRecoveryAvailable ? "true" : "false";
    json += '}';
    json += ",\"members\":[";
    bool first = true;
    const uint32_t nowMs = millis();
    for (size_t i = 0; i < VoyantController::maxMembers - 1; ++i) {
        const auto& member = snapshot.members[i];
        if (!member.used) {
            continue;
        }
        if (!first) json += ',';
        first = false;
        json += "{\"mac\":\"" + macText(member.mac) + "\",\"paired\":";
        json += member.paired ? "true" : "false";
        json += ",\"reachable\":";
        json += snapshot.reachable[i] ? "true" : "false";
        json += ",\"clockReady\":";
        json += snapshot.clockReady[i] ? "true" : "false";
        json += ",\"clockRttMs\":";
        json += snapshot.clockReady[i] ? String(snapshot.clockRttMs[i]) : String("null");
        json += ",\"clockUncertaintyMs\":";
        json += snapshot.clockReady[i] ? String(snapshot.clockUncertaintyMs[i]) : String("null");
        json += ",\"battery\":";
        const GroupPeer* peer = nullptr;
        for (const auto& device : snapshot.devices) {
            if (device.mac == member.mac && device.boot == member.boot
                && device.compatible) {
                peer = &device;
                break;
            }
        }
        if (peer) appendBattery(json, peer->battery, nowMs - peer->lastSeenMs);
        else json += "null";
        json += '}';
    }
    json += "],\"devices\":[";
    first = true;
    for (const auto& device : snapshot.devices) {
        if (!device.active) {
            continue;
        }
        if (!first) {
            json += ',';
        }
        first = false;
        json += "{\"mac\":\"";
        json += macText(device.mac);
        json += "\",\"ageMs\":";
        json += String(nowMs - device.lastSeenMs);
        json += ",\"compatible\":";
        json += device.compatible ? "true" : "false";
        json += ",\"role\":\"";
        json += roleName(device.role);
        json += '"';
        json += ",\"name\":\"";
        if (device.compatible) network::WebPortal::appendDeviceName(json, device.name);
        json += '"';
        json += ",\"battery\":";
        if (device.compatible) appendBattery(json, device.battery, nowMs - device.lastSeenMs);
        else json += "null";
        json += '}';
    }
    json += "],\"capabilities\":[\"Groupe\",\"Séries synchronisées\",\"Réglages\",\"OTA\"],\"otaReturn\":\"/settings.html\"";
    network::WebPortal::appendRadioHealth(json, snapshot.health);
    if (includeNeighbors) portal_.appendNeighbors(json);
    json += ",\"operation\":";
    appendOperation(json, snapshot.operation);
    json += '}';
}

void DiagnosticServer::appendBattery(String& json, const BatteryStatus& battery, uint32_t ageMs) {
    json += "{\"state\":\"";
    json += batteryStateName(battery.state);
    json += "\",\"millivolts\":";
    json += batteryMeasured(battery) ? String(battery.millivolts) : String("null");
    json += ",\"percent\":";
    json += batteryMeasured(battery) ? String(battery.percent) : String("null");
    json += ",\"ageMs\":";
    json += String(ageMs);
    json += '}';
}

void DiagnosticServer::appendOperation(String& json, const VoyantOperation& operation) {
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
        json += ",\"refusal\":{\"reason\":\"" + String(operation.refusal)
            + "\",\"member\":\"" + macText(operation.refusedMember)
            + "\",\"usable\":" + String(stats.usable)
            + ",\"expired\":" + String(stats.expired)
            + ",\"slow\":" + String(stats.slow)
            + ",\"newestAgeMs\":" + (stats.newestAgeMs == UINT32_MAX ? String("null") : String(stats.newestAgeMs))
            + ",\"worstRecentRttMs\":" + String(stats.worstRecentRttMs)
            + ",\"uncertaintyMs\":" + (stats.usable < ClockSyncEstimator::minimumSamples
                ? String("null") : String(stats.uncertaintyMs)) + "}";
    }
#endif
    json += ",\"targets\":[";
    for (size_t i = 0; i < operation.count; ++i) {
        if (i) json += ',';
        const auto& target = operation.targets[i];
        json += "{\"mac\":\"" + macText(target.mac) + "\",\"confirmation\":\"";
        json += confirmationName(target.confirmation);
        json += "\",\"result\":\"";
        json += resultName(target.result);
        if (operation.rollbackAttempted) {
            json += "\",\"rollbackRequired\":";
            json += target.rollbackRequired ? "true" : "false";
            json += ",\"rollbackConfirmation\":\"";
            json += confirmationName(target.rollbackConfirmation);
            json += "\",\"rollbackResult\":\"";
            json += resultName(target.rollbackResult);
        }
        json += "\"}";
    }
    json += "]}";
}

void DiagnosticServer::sendStatus(AsyncWebServerRequest* request) {
    // HTTP runs on another task; WebSocket broadcasts run on the snapshot's writer task.
    Snapshot snapshot;
    portENTER_CRITICAL(&snapshotLock_);
    snapshot = snapshot_;
    portEXIT_CRITICAL(&snapshotLock_);
    String body;
    appendStatus(body, snapshot, true);
    AsyncWebServerResponse* response = request->beginResponse(200, "application/json; charset=utf-8", body);
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    response->addHeader("X-Free-Heap", String(ESP.getFreeHeap()));
    response->addHeader("X-Min-Free-Heap", String(ESP.getMinFreeHeap()));
    response->addHeader("X-Max-Alloc-Heap", String(ESP.getMaxAllocHeap()));
#endif
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
}

void DiagnosticServer::sendDisciplines(AsyncWebServerRequest* request) {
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
    AsyncWebServerResponse* response = request->beginResponse(
        200, "application/json; charset=utf-8", body);
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
}

} // namespace prestatir
