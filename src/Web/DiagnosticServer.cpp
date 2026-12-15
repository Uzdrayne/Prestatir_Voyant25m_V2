#include "DiagnosticServer.h"

#include <ArduinoJson.h>
#include <string.h>

#include "EmbeddedAssets.h"
#include "../Game/Disciplines.h"

namespace prestatir {
namespace {
bool acceptsGzip(String encodings) {
    encodings.toLowerCase();
    encodings.replace(" ", "");
    encodings.replace("\t", "");
    bool wildcard = false;
    int start = 0;
    while (start < static_cast<int>(encodings.length())) {
        int end = encodings.indexOf(',', start);
        if (end < 0) end = encodings.length();
        const String item = encodings.substring(start, end);
        const int param = item.indexOf(';');
        const String coding = param < 0 ? item : item.substring(0, param);
        const bool allowed = param < 0 || (item.substring(param).startsWith(";q=")
            && item.substring(param + 3).toFloat() > 0);
        if (coding == "gzip") return allowed;
        if (coding == "*") wildcard = allowed;
        start = end + 1;
    }
    return wildcard;
}

String macText(const MacAddress& mac) {
    char text[18];
    snprintf(text, sizeof(text), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac.bytes[0], mac.bytes[1], mac.bytes[2], mac.bytes[3], mac.bytes[4], mac.bytes[5]);
    return String(text);
}

// Les noms ont déjà été validés (pas de caractère de contrôle) : seuls " et \ doivent être échappés.
void appendEscaped(String& json, const char* text) {
    for (const char* c = text; *c; ++c) {
        if (*c == '"' || *c == '\\') json += '\\';
        json += *c;
    }
}

}

bool DiagnosticServer::begin(const IPAddress& address, const char* ssid, bool discoveryReady) {
    ssid_ = ssid;
    portalUrl_ = "http://" + address.toString() + "/";
    discoveryReady_ = discoveryReady;
    commands_ = xQueueCreate(1, sizeof(Command));
    events_ = xQueueCreate(16, sizeof(SocketEvent));
    if (!commands_ || !events_) {
        Serial.println("ERROR: web queue allocation failed");
        if (commands_) vQueueDelete(commands_);
        if (events_) vQueueDelete(events_);
        commands_ = nullptr;
        events_ = nullptr;
        return false;
    }
    if (!dns_.start(53, "*", address)) {
        Serial.println("ERROR: captive DNS server failed");
        vQueueDelete(commands_);
        vQueueDelete(events_);
        commands_ = nullptr;
        events_ = nullptr;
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
    socket_.setFilter([](AsyncWebServerRequest* request) {
        return (!request->hasHeader("Origin")
                || request->getHeader("Origin")->value() == "http://" + request->host())
            && (!request->hasHeader("Sec-Fetch-Site")
                || request->getHeader("Sec-Fetch-Site")->value() != "cross-site");
    });
    socket_.onEvent([this](AsyncWebSocket*, AsyncWebSocketClient* client, AwsEventType type,
                          void* arg, uint8_t* data, size_t length) {
        socketEvent(client, type, arg, data, length);
    });
    server_.addHandler(&socket_);
    server_.onNotFound([this](AsyncWebServerRequest* request) {
        handleOtherRequest(request);
    });
    server_.begin();
    return true;
}

void DiagnosticServer::publish(const GroupController& group, uint32_t droppedEvents, uint32_t nowMs) {
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    const uint32_t startedUs = micros();
#endif
    Snapshot next;
    memcpy(next.devices, group.peers(), sizeof(next.devices));
    for (size_t i = 0; i < GroupController::maxPeers; ++i) {
        next.batteryFresh[i] = next.devices[i].active && nowMs - next.devices[i].lastSeenMs < 3000;
    }
    for (size_t i = 0; i < GroupController::maxMembers - 1; ++i) {
        const auto& member = group.members()[i];
        if (!member.used) continue;
        next.members[i].used = true;
        next.members[i].mac = member.mac;
        next.members[i].boot = member.boot;
        next.members[i].paired = member.paired;
        next.reachable[i] = group.memberReachable(member, nowMs);
        ClockQuality quality{};
        next.clockReady[i] = next.reachable[i]
            && group.clockQuality(member.mac, nowMs, clockReadinessMaxAgeMs,
                                  clockReadinessMaxRoundTripMs,
                                  clockReadinessMaxUncertaintyMs, quality);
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
    next.droppedEvents = droppedEvents;
    const WebReceipt* completed = nullptr;
    if (commandInFlight_ && next.operation.requestId == pendingRequestId_ && !next.operation.running) {
        commandInFlight_ = false;
        completed = journal_.complete(next.operation);
    }
    next.busy = commandInFlight_;
    portENTER_CRITICAL(&snapshotLock_);
    snapshot_ = next;
    portEXIT_CRITICAL(&snapshotLock_);
    if (completed) {
        for (const auto& session : sessions_) {
            if (session.active && session.journal >= 0
                && strcmp(journal_.receipt(session.journal).client, completed->client) == 0) {
                sendReceipt(session.client, *completed);
            }
        }
    }
    if (nowMs - lastCheckMs_ >= 50) {
        lastCheckMs_ = nowMs;
        const bool seriesActive = next.seriesState == SeriesSessionState::Scheduled
            || next.seriesState == SeriesSessionState::Running;
        if (changed(next, lastPublished_)
            || (seriesActive && nowMs - lastPushMs_ >= 500)
            || nowMs - lastPushMs_ >= 1000) {
            lastPublished_ = next;
            lastPushMs_ = nowMs;
            for (auto& session : sessions_) {
                if (session.active && session.journal >= 0) session.statePending = true;
            }
        }
        flushStates();
    }
#ifdef PRESTATIR_TIMING_DIAGNOSTICS
    publishUs_ += micros() - startedUs;
#endif
}

void DiagnosticServer::appendStatus(String& json, const Snapshot& snapshot) {
    size_t capacity = json.length() + 1280;
    for (const auto& device : snapshot.devices) if (device.active) capacity += 200;
    for (const auto& member : snapshot.members) if (member.used) capacity += 256;
    if (!json.reserve(capacity)) Serial.println("WARN: status buffer preallocation failed");
    json += "{\"ap\":\"" + ssid_ + "\",\"discoveryReady\":";
    json += discoveryReady_ ? "true" : "false";
    json += ",\"self\":\"" + macText(snapshot.self) + "\",\"role\":\"";
    json += roleName(snapshot.role);
    json += "\",\"owner\":\"" + macText(snapshot.owner) + "\",\"groupId\":";
    json += String(snapshot.group);
    json += ",\"bootId\":";
    json += String(snapshot.boot);
    json += ",\"green\":";
    json += snapshot.green ? "true" : "false";
    json += ",\"busy\":";
    json += snapshot.busy ? "true" : "false";
    json += ",\"battery\":";
    appendBattery(json, snapshot.battery, 0);
    json += ",\"settings\":{\"name\":\"";
    appendEscaped(json, snapshot.settings.name);
    json += "\",\"redPercent\":" + String(snapshot.settings.redPercent)
        + ",\"greenPercent\":" + String(snapshot.settings.greenPercent)
        + ",\"revision\":" + String(snapshot.settingsRevision)
        + ",\"saveFailed\":" + String(snapshot.settingsSaveFailed ? "true" : "false")
        + ",\"firmware\":\"v" + OtaUpdate::version() + " \\u00b7 radio v" + String(groupProtocolVersion) + "\"}";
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
    for (size_t i = 0; i < GroupController::maxMembers - 1; ++i) {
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
        json += ",\"battery\":";
        const GroupPeer* peer = nullptr;
        for (const auto& device : snapshot.devices) {
            if (device.mac == member.mac && device.boot == member.boot
                && device.protocolVersion == groupProtocolVersion) {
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
        if (device.compatible) appendEscaped(json, device.name);
        json += '"';
        json += ",\"battery\":";
        if (device.compatible) appendBattery(json, device.battery, nowMs - device.lastSeenMs);
        else json += "null";
        json += '}';
    }
    json += "],\"droppedEvents\":";
    json += String(snapshot.droppedEvents);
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

void DiagnosticServer::appendOperation(String& json, const GroupOperation& operation) {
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
            + ",\"uncertaintyMs\":" + (stats.usable < 3 ? String("null") : String(stats.uncertaintyMs)) + "}";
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
    appendStatus(body, snapshot);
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

void DiagnosticServer::handleOtherRequest(AsyncWebServerRequest* request) {
    const String path = request->url();
    if (request->method() == HTTP_GET) {
        if (path == "/generate_204" || path == "/gen_204"
            || path == "/hotspot-detect.html" || path == "/connecttest.txt"
            || path == "/ncsi.txt" || path == "/redirect" || path == "/fwlink") {
            request->redirect(portalUrl_);
            return;
        }
        const String assetPath = path == "/" ? "/index.html" : path;
        for (size_t i = 0; i < embeddedAssetCount; ++i) {
            const auto& asset = embeddedAssets[i];
            const bool versioned = asset.versionedPath && assetPath == asset.versionedPath;
            if (versioned || assetPath == asset.path) {
                const String& validator = request->header("If-None-Match");
                const bool cached = validator == asset.etag || validator == "*";
                const bool gzip = asset.gzipData && !cached && acceptsGzip(request->header("Accept-Encoding"));
                auto* response = cached ? request->beginResponse(304)
                    : request->beginResponse(200, asset.contentType, gzip ? asset.gzipData : asset.data,
                                             gzip ? asset.gzipSize : asset.size);
                if (gzip) response->addHeader("Content-Encoding", "gzip");
                if (asset.gzipData) response->addHeader("Vary", "Accept-Encoding");
                response->addHeader("ETag", asset.etag);
                response->addHeader("Cache-Control", versioned
                    ? "public, max-age=31536000, immutable" : "no-cache");
                request->send(response);
                return;
            }
        }
    }
    request->send(404, "text/plain; charset=utf-8", "Not found");
}

} // namespace prestatir
