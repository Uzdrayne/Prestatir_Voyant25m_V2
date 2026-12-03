#include "DiagnosticServer.h"

#include <ArduinoJson.h>
#include <string.h>

#include "EmbeddedAssets.h"
#include "../Game/Disciplines.h"

namespace prestatir {
namespace {
String macText(const MacAddress& mac) {
    char text[18];
    snprintf(text, sizeof(text), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac.bytes[0], mac.bytes[1], mac.bytes[2], mac.bytes[3], mac.bytes[4], mac.bytes[5]);
    return String(text);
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
    Snapshot next;
    memcpy(next.devices, group.peers(), sizeof(next.devices));
    memcpy(next.members, group.members(), sizeof(next.members));
    for (size_t i = 0; i < GroupController::maxMembers - 1; ++i) {
        next.reachable[i] = group.memberReachable(next.members[i], nowMs);
        ClockQuality quality{};
        next.clockReady[i] = next.members[i].used
            && group.clockQuality(next.members[i].mac, nowMs, clockReadinessMaxAgeMs,
                                  clockReadinessMaxRoundTripMs,
                                  clockReadinessMaxUncertaintyMs, quality);
    }
    next.self = group.self();
    next.owner = group.owner();
    next.role = group.role();
    next.group = group.group();
    next.boot = group.boot();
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
            || nowMs - lastPushMs_ >= 5000) {
            lastPublished_ = next;
            lastPushMs_ = nowMs;
            sendState();
        }
    }
}

String DiagnosticServer::statusJson() {
    Snapshot snapshot;
    portENTER_CRITICAL(&snapshotLock_);
    snapshot = snapshot_;
    portEXIT_CRITICAL(&snapshotLock_);

    String json = "{\"ap\":\"" + ssid_ + "\",\"discoveryReady\":";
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
    json += '}';
    json += ",\"members\":[";
    bool first = true;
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
        json += snapshot.clockReady[i] ? "true}" : "false}";
    }
    json += "],\"devices\":[";
    first = true;
    const uint32_t nowMs = millis();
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
        json += '}';
    }
    json += "],\"droppedEvents\":";
    json += String(snapshot.droppedEvents);
    json += ",\"operation\":";
    appendOperation(json, snapshot.operation);
    json += '}';
    return json;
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
    json += ",\"rollbackAttempted\":";
    json += operation.rollbackAttempted ? "true" : "false";
    json += ",\"rollingBack\":";
    json += operation.rollingBack ? "true" : "false";
    json += ",\"rollbackComplete\":";
    json += operation.rollbackComplete ? "true" : "false";
    json += ",\"result\":\"";
    json += resultName(operation.result);
    json += "\",\"targets\":[";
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
    AsyncWebServerResponse* response = request->beginResponse(200, "application/json; charset=utf-8", statusJson());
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
            if (assetPath == asset.path) {
                AsyncWebServerResponse* response = request->beginResponse(
                    200, asset.contentType, asset.data, asset.size);
                response->addHeader("Cache-Control", "no-store");
                request->send(response);
                return;
            }
        }
    }
    request->send(404, "text/plain; charset=utf-8", "Not found");
}

} // namespace prestatir
