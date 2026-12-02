#include "DiagnosticServer.h"

#include <string.h>

#include "EmbeddedAssets.h"

namespace prestatir {
namespace {
String macText(const MacAddress& mac) {
    char text[18];
    snprintf(text, sizeof(text), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac.bytes[0], mac.bytes[1], mac.bytes[2], mac.bytes[3], mac.bytes[4], mac.bytes[5]);
    return String(text);
}

bool parseMac(const String& text, MacAddress& mac) {
    if (text.length() != 17) {
        return false;
    }
    for (size_t i = 0; i < 6; ++i) {
        uint8_t value = 0;
        for (size_t digit = 0; digit < 2; ++digit) {
            const char c = text[i * 3 + digit];
            const int hex = c >= '0' && c <= '9' ? c - '0'
                : c >= 'A' && c <= 'F' ? c - 'A' + 10
                : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (hex < 0) {
                return false;
            }
            value = static_cast<uint8_t>(value * 16 + hex);
        }
        mac.bytes[i] = value;
        if (i < 5 && text[i * 3 + 2] != ':') {
            return false;
        }
    }
    return true;
}
}

bool DiagnosticServer::begin(const IPAddress& address, const char* ssid, bool discoveryReady) {
    ssid_ = ssid;
    portalUrl_ = "http://" + address.toString() + "/";
    discoveryReady_ = discoveryReady;
    commands_ = xQueueCreate(1, sizeof(Command));
    if (!commands_) {
        Serial.println("ERROR: web command queue allocation failed");
        return false;
    }
    if (!dns_.start(53, "*", address)) {
        Serial.println("ERROR: captive DNS server failed");
        vQueueDelete(commands_);
        commands_ = nullptr;
        return false;
    }
    server_.on("/api/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        sendStatus(request);
    });
    server_.on("/api/action", HTTP_POST, [this](AsyncWebServerRequest* request) {
        acceptCommand(request);
    });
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
    }
    next.self = group.self();
    next.owner = group.owner();
    next.role = group.role();
    next.group = group.group();
    next.boot = group.boot();
    next.green = group.greenOn();
    next.operation = group.operation();
    next.droppedEvents = droppedEvents;
    portENTER_CRITICAL(&snapshotLock_);
    snapshot_ = next;
    if (next.operation.requestId == pendingRequestId_ && !next.operation.running) {
        commandInFlight_ = false;
    }
    portEXIT_CRITICAL(&snapshotLock_);
}

void DiagnosticServer::sendStatus(AsyncWebServerRequest* request) {
    Snapshot snapshot;
    portENTER_CRITICAL(&snapshotLock_);
    snapshot = snapshot_;
    const bool busy = commandInFlight_;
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
    json += busy ? "true" : "false";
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
        json += snapshot.reachable[i] ? "true}" : "false}";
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
        json += device.boot ? "true" : "false";
        json += ",\"role\":\"";
        json += roleName(device.role);
        json += '"';
        json += '}';
    }
    json += "],\"droppedEvents\":";
    json += String(snapshot.droppedEvents);
    json += ",\"operation\":{\"requestId\":";
    json += String(snapshot.operation.requestId);
    json += ",\"action\":\"";
    json += actionName(snapshot.operation.action);
    json += "\",\"running\":";
    json += snapshot.operation.running ? "true" : "false";
    json += ",\"result\":\"";
    json += resultName(snapshot.operation.result);
    json += "\",\"targets\":[";
    for (size_t i = 0; i < snapshot.operation.count; ++i) {
        if (i) json += ',';
        const auto& target = snapshot.operation.targets[i];
        json += "{\"mac\":\"" + macText(target.mac) + "\",\"confirmation\":\"";
        json += confirmationName(target.confirmation);
        json += "\",\"result\":\"";
        json += resultName(target.result);
        json += "\"}";
    }
    json += "]}";
    json += '}';
    AsyncWebServerResponse* response = request->beginResponse(200, "application/json; charset=utf-8", json);
    response->addHeader("Cache-Control", "no-store");
    request->send(response);
}

void DiagnosticServer::acceptCommand(AsyncWebServerRequest* request) {
    if (!discoveryReady_) {
        request->send(503, "application/json", "{\"error\":\"radio-unavailable\"}");
        return;
    }
    if ((request->hasHeader("Origin")
            && request->getHeader("Origin")->value() != "http://" + request->host())
        || (request->hasHeader("Sec-Fetch-Site")
            && request->getHeader("Sec-Fetch-Site")->value() == "cross-site")) {
        request->send(403, "application/json", "{\"error\":\"origin\"}");
        return;
    }
    if (!request->hasParam("action", true)) {
        request->send(400, "application/json", "{\"error\":\"missing-action\"}");
        return;
    }
    const String name = request->getParam("action", true)->value();
    Command command;
    bool known = false;
    for (Action action : {Action::Create, Action::Pair, Action::Unpair, Action::Identify,
                          Action::GreenOn, Action::GreenOff, Action::Dissolve}) {
        if (name == actionName(action)) {
            command.action = action;
            known = true;
            break;
        }
    }
    if (!known || ((command.action == Action::Pair || command.action == Action::Unpair
            || command.action == Action::Identify)
        && (!request->hasParam("mac", true)
            || !parseMac(request->getParam("mac", true)->value(), command.target)))) {
        request->send(400, "application/json", "{\"error\":\"invalid-command\"}");
        return;
    }
    portENTER_CRITICAL(&snapshotLock_);
    const bool busy = commandInFlight_;
    if (!busy) {
        commandInFlight_ = true;
        if (++nextRequestId_ == 0) ++nextRequestId_;
        command.requestId = nextRequestId_;
        pendingRequestId_ = command.requestId;
    }
    portEXIT_CRITICAL(&snapshotLock_);
    if (busy) {
        request->send(409, "application/json", "{\"error\":\"command-in-progress\"}");
        return;
    }
    if (xQueueSend(commands_, &command, 0) != pdTRUE) {
        portENTER_CRITICAL(&snapshotLock_);
        commandInFlight_ = false;
        portEXIT_CRITICAL(&snapshotLock_);
        Serial.println("ERROR: web command queue full");
        request->send(503, "application/json", "{\"error\":\"queue-full\"}");
        return;
    }
    request->send(202, "application/json", "{\"requestId\":" + String(command.requestId) + "}");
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
